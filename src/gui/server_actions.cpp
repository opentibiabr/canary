/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/server_actions.hpp"

#include "config/configmanager.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "game/scheduling/save_manager.hpp"
#include "gui/text_encoding.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/global/globalevent.hpp"
#include "lua/scripts/lua_environment.hpp"

#include <csignal>

#ifndef USE_PRECOMPILED_HEADERS
	#include <iterator>
	#include <utility>
#endif

namespace gui {
	namespace {
		constexpr uint32_t ShutdownRetryInterval = 5000;

		bool isServerRunning() {
			const auto gameState = g_game().getGameState();
			return gameState == GAME_STATE_NORMAL || gameState == GAME_STATE_CLOSED || gameState == GAME_STATE_MAINTAIN;
		}

		/** The hirelings are only kept by the scripts, which save them with a function of their own. */
		void saveHirelings() {
			lua_State* L = g_luaEnvironment().getLuaState();
			lua_getglobal(L, "SaveHirelings");
			if (!lua_isfunction(L, -1)) {
				lua_pop(L, 1);
				return;
			}
			if (!Lua::reserveScriptEnv()) {
				lua_pop(L, 1);
				g_logger().error("[Server window] Could not save the hirelings: too many nested script calls");
				return;
			}
			// The error handler of protectedCall needs it.
			Lua::getScriptEnv()->setScriptId(EVENT_ID_USER, &g_luaEnvironment());
			if (Lua::protectedCall(L, 0, 0) != 0) {
				g_logger().error("[Server window] Could not save the hirelings: {}", Lua::popString(L));
			}
			Lua::resetScriptEnv();
		}

		/** Same sequence as the /save and /reload talkactions. */
		void saveServer() {
			g_globalEvents().save();
			g_saveManager().scheduleAll();
			saveHirelings();
		}

		void reload(Reload_t reloadType) {
			if (!g_configManager().getBoolean(ALLOW_RELOAD)) {
				g_logger().warn("[Server window] Reload is disabled, set allowReload in {} to use it", g_configManager().getConfigFileLua());
				return;
			}

			// Same sequence as the /reload talkaction.
			g_logger().info("[Server window] Reloading {}...", magic_enum::enum_name(reloadType));
			saveServer();
			GameReload::init(reloadType);
			lua_gc(g_luaEnvironment().getLuaState(), LUA_GCCOLLECT, 0);
		}

		/**
		 * Takes the Ctrl+C path. The signal waits in the io_service when the main thread
		 * has not reached ServiceManager::run() yet; setting the game state directly at
		 * that moment would stop a manager that then starts and never ends.
		 */
		void requestShutdown() {
			if (!isServerRunning()) {
				return;
			}
			std::raise(SIGTERM);
			// The signal is lost if the dispatcher is full when it arrives, and the window only asks once.
			g_dispatcher().scheduleEvent(ShutdownRetryInterval, requestShutdown, "ServerGui::requestShutdown", DispatcherLane::Maintenance);
		}
	}

	void ActionQueue::push(Action action) {
		std::scoped_lock lock(mutex);
		actions.emplace_back(std::move(action));
	}

	std::deque<Action> ActionQueue::drain() {
		std::scoped_lock lock(mutex);
		return std::exchange(actions, {});
	}

	void ActionQueue::restore(std::deque<Action> pending) {
		std::scoped_lock lock(mutex);
		pending.insert(pending.end(), std::make_move_iterator(actions.begin()), std::make_move_iterator(actions.end()));
		actions = std::move(pending);
	}

	void executeAction(const Action &action) {
		if (!isServerRunning()) {
			g_logger().warn("[Server window] Ignored {}: the server is not running", magic_enum::enum_name(action.type));
			return;
		}

		switch (action.type) {
			case ActionType::Save:
				g_logger().info("[Server window] Saving the server...");
				saveServer();
				break;
			case ActionType::Reload:
				reload(action.reloadType);
				break;
			case ActionType::Open:
				g_logger().info("[Server window] Opening the server");
				g_game().setGameState(GAME_STATE_NORMAL);
				break;
			case ActionType::Close:
				g_logger().info("[Server window] Closing the server");
				g_game().setGameState(GAME_STATE_CLOSED);
				break;
			case ActionType::Broadcast:
				g_game().broadcastMessage(utf8ToLatin1(action.text), MESSAGE_GAME_HIGHLIGHT);
				break;
			case ActionType::Shutdown:
				g_logger().info("[Server window] Shutting down the server");
				requestShutdown();
				break;
		}
	}
}
