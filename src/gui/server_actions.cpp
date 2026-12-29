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
		bool isServerRunning() {
			const auto gameState = g_game().getGameState();
			return gameState == GAME_STATE_NORMAL || gameState == GAME_STATE_CLOSED || gameState == GAME_STATE_CLOSING || gameState == GAME_STATE_MAINTAIN;
		}

		/** The hirelings are only kept by the scripts, which save them with a function of their own. */
		bool saveHirelings() {
			lua_State* L = g_luaEnvironment().getLuaState();
			lua_getglobal(L, "SaveHirelings");
			if (!lua_isfunction(L, -1)) {
				lua_pop(L, 1);
				return true;
			}
			if (!Lua::reserveScriptEnv()) {
				lua_pop(L, 1);
				g_logger().error("[Server window] Could not save the hirelings: too many nested script calls");
				return false;
			}
			// The error handler of protectedCall needs it.
			Lua::getScriptEnv()->setScriptId(EVENT_ID_USER, &g_luaEnvironment());
			bool saved = Lua::protectedCall(L, 0, 1) == 0;
			if (saved) {
				// Only an explicit false is a failure: the function may return nothing.
				saved = !lua_isboolean(L, -1) || lua_toboolean(L, -1);
				lua_pop(L, 1);
			} else {
				g_logger().error("[Server window] Could not save the hirelings: {}", Lua::popString(L));
			}
			Lua::resetScriptEnv();
			return saved;
		}

		struct SaveResult {
			bool server;
			bool hirelings;
		};

		/** Same sequence as the /save and /reload talkactions. */
		SaveResult saveServer() {
			g_globalEvents().save();
			const bool saved = g_saveManager().scheduleAll();
			return { .server = saved, .hirelings = saveHirelings() };
		}

		ActionResult reload(Reload_t reloadType) {
			if (!g_configManager().getBoolean(ALLOW_RELOAD)) {
				g_logger().warn("[Server window] Reload is disabled, set allowReload in {} to use it", g_configManager().getConfigFileLua());
				return ActionResult::Failed;
			}

			// Same sequence as the /reload talkaction.
			g_logger().info("[Server window] Reloading {}...", magic_enum::enum_name(reloadType));
			const auto saved = saveServer();
			if (!saved.hirelings) {
				// A Core reload clears the hirelings in memory, with whatever was not saved.
				g_logger().error("[Server window] Reload cancelled: the hirelings were not saved");
				return ActionResult::Failed;
			}
			const bool reloaded = GameReload::init(reloadType);
			lua_gc(g_luaEnvironment().getLuaState(), LUA_GCCOLLECT, 0);
			if (!saved.server) {
				return ActionResult::SaveFailed;
			}
			return reloaded ? ActionResult::Done : ActionResult::Failed;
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

	ActionResult executeAction(const Action &action) {
		if (!isServerRunning()) {
			g_logger().warn("[Server window] Ignored {}: the server is not running", magic_enum::enum_name(action.type));
			return ActionResult::NotReported;
		}

		switch (action.type) {
			case ActionType::Save: {
				g_logger().info("[Server window] Saving the server...");
				const auto saved = saveServer();
				if (!saved.server || !saved.hirelings) {
					return ActionResult::SaveFailed;
				}
				return g_configManager().getBoolean(TOGGLE_SAVE_ASYNC) ? ActionResult::Started : ActionResult::Done;
			}
			case ActionType::Reload:
				return reload(action.reloadType);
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
				return ActionResult::Done;
			case ActionType::Shutdown:
				// Takes the Ctrl+C path. The signal waits in the io_service when the main thread
				// has not reached ServiceManager::run() yet; setting the game state directly at
				// that moment would stop a manager that then starts and never ends.
				g_logger().info("[Server window] Shutting down the server");
				std::raise(SIGTERM);
				break;
		}
		return ActionResult::NotReported;
	}
}
