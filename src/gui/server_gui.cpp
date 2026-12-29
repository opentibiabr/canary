/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/server_gui.hpp"

#include "config/configmanager.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "gui/log_sink.hpp"
#include "gui/server_window.hpp"
#include "gui/shared_state.hpp"
#include "gui/text_encoding.hpp"
#include "lib/thread/thread_pool.hpp"
#include "server/network/protocol/protocolstatus.hpp"
#include "utils/tools.hpp"

#include <csignal>

namespace gui {
	namespace {
		constexpr uint32_t ActionInterval = 250;
		constexpr int64_t SnapshotInterval = 1000;
		constexpr int64_t ShutdownRetryInterval = 5000;
		constexpr std::string_view DisableArgument = "--no-gui";

		ServerStatus toServerStatus(GameState_t gameState) {
			switch (gameState) {
				case GAME_STATE_NORMAL:
					return ServerStatus::Online;
				case GAME_STATE_CLOSED:
				case GAME_STATE_CLOSING:
					return ServerStatus::Closed;
				case GAME_STATE_MAINTAIN:
					return ServerStatus::Maintenance;
				case GAME_STATE_SHUTDOWN:
					return ServerStatus::ShuttingDown;
				default:
					return ServerStatus::Starting;
			}
		}

		ServerSnapshot captureSnapshot() {
			const auto &game = g_game();
			ServerSnapshot snapshot;
			snapshot.status = toServerStatus(game.getGameState());
			snapshot.serverName = toUtf8(g_configManager().getString(SERVER_NAME));
			snapshot.uptimeSeconds = static_cast<uint64_t>(OTSYS_TIME() - ProtocolStatus::start) / 1000;
			snapshot.players = game.getPlayersOnline();
			snapshot.playersRecord = game.getPlayersRecord();
			snapshot.monsters = game.getMonstersOnline();
			snapshot.npcs = game.getNpcsOnline();
			snapshot.reloadAllowed = g_configManager().getBoolean(ALLOW_RELOAD);

			snapshot.playerRows.reserve(snapshot.players);
			for (const auto &[_, player] : game.getPlayers()) {
				const auto &position = player->getPosition();
				const auto &vocation = player->getVocation();
				snapshot.playerRows.emplace_back(toUtf8(player->getName()), vocation ? vocation->getVocName() : std::string(), player->getLevel(), position.x, position.y, position.z);
			}
			std::ranges::sort(snapshot.playerRows, {}, &PlayerRow::name);
			return snapshot;
		}

		void runAction(const Action &action, const std::weak_ptr<SharedState> &weakState) {
			const auto result = executeAction(action);
			if (const auto state = weakState.lock(); state && result != ActionResult::NotReported) {
				state->report({ .type = action.type, .result = result });
			}
		}

		/** Runs on the dispatcher for as long as it does. */
		void scheduleUpdates(const std::shared_ptr<SharedState> &state) {
			g_dispatcher().cycleEvent(
				ActionInterval,
				[weakState = std::weak_ptr<SharedState>(state), nextSnapshot = int64_t { 0 }, nextShutdown = int64_t { 0 }]() mutable {
					const auto state = weakState.lock();
					if (!state) {
						return;
					}

					const auto now = OTSYS_TIME();
					auto actions = state->actions.drain();
					while (!actions.empty() && g_dispatcher().addEvent([action = actions.front(), weakState] { runAction(action, weakState); }, "ServerGui::executeAction")) {
						if (actions.front().type == ActionType::Shutdown) {
							nextShutdown = now + ShutdownRetryInterval;
						}
						actions.pop_front();
					}
					if (!actions.empty()) {
						// The dispatcher is full: the next cycle tries again, in the same order.
						state->actions.restore(std::move(actions));
					}

					// The signal of a shutdown is lost if the dispatcher is full when it arrives, and the window only asks once.
					if (nextShutdown != 0 && now >= nextShutdown && g_game().getGameState() != GAME_STATE_SHUTDOWN) {
						nextShutdown = now + ShutdownRetryInterval;
						executeAction({ .type = ActionType::Shutdown });
					}

					// If the startup failed, the configuration may be empty, and each read of it would log a warning.
					if (now >= nextSnapshot && !state->isWindowGone() && g_game().getGameState() != GAME_STATE_STARTUP) {
						nextSnapshot = now + SnapshotInterval;
						state->snapshots.publish(captureSnapshot());
					}
				},
				"ServerGui::update", DispatcherLane::Maintenance
			);
		}

		void runWindow(const std::stop_token &stopToken, const std::shared_ptr<SharedState> &state, ConsoleTakeover &console) {
			ThreadPool::setCurrentThreadName("canary-gui");

			// Nothing may leave this function: an exception would end the whole server.
			std::string failure;
			try {
				ServerWindow window(state);
				failure = window.run(stopToken, [&console] { console.take(); });
			} catch (const std::exception &exception) {
				failure = exception.what();
			} catch (...) {
				failure = "unknown error";
			}

			if (!failure.empty()) {
				console.giveBack();
			}
			state->logs->close();
			state->setWindowGone();
			if (!failure.empty()) {
				g_logger().warn("The server window is not available, continuing in the console: {}", failure);
			}
		}
	}

	bool isDisabledByArgument() {
		const std::span<char*> arguments(__argv, static_cast<size_t>(__argc));
		return std::ranges::any_of(arguments, [](const char* argument) { return argument && DisableArgument == argument; });
	}

	ServerGui::ServerGui() :
		state(std::make_shared<SharedState>(getLogBuffer())) {
		if (isDisabledByArgument()) {
			state->logs->close();
			state->setWindowGone();
			return;
		}

		scheduleUpdates(state);
		windowThread = std::jthread([this](const std::stop_token &stopToken) { runWindow(stopToken, state, console); });
	}

	ServerGui::~ServerGui() {
		windowThread.request_stop();
		if (windowThread.joinable()) {
			windowThread.join();
		}
		state->logs->close();
	}

	bool ServerGui::waitForClose() const {
		state->startupFailed = true;
		// The handler of the server only runs once it is online. There is nothing to save, so Ctrl+C can end the process.
		std::signal(SIGINT, SIG_DFL);
		std::unique_lock lock(state->mutex);
		if (!state->windowGone && !state->closeRequested) {
			g_logger().error("Close the server window to exit...");
		}
		state->changed.wait(lock, [this] { return state->closeRequested || state->windowGone; });
		return state->closeRequested;
	}
}
