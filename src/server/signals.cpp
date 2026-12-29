/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/signals.hpp"

#include "config/configmanager.hpp"
#include "creatures/appearance/mounts/mounts.hpp"
#include "creatures/interactions/chat/chat.hpp"
#include "game/functions/game_reload.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "game/scheduling/save_manager.hpp"
#include "lua/creature/events.hpp"
#include "lua/global/globalevent.hpp"
#include "lua/scripts/lua_environment.hpp"
#include "lib/di/container.hpp"

Signals::Signals(asio::io_service &service) :
	set(service) {
	set.add(SIGINT);
	set.add(SIGTERM);
#ifndef _WIN32
	set.add(SIGUSR1);
	set.add(SIGHUP);
#else
	// Not part of the signal set: closing the console window also raises SIGBREAK, and
	// Windows terminates the process as soon as that handler returns.
	{
		std::scoped_lock lock(breakServiceMutex);
		breakService = &service;
	}
	signal(SIGBREAK, breakSignalHandler);
#endif

	asyncWait();
}

Signals::~Signals() {
#ifdef _WIN32
	// A console event can still arrive while the process exits, after the service is gone.
	std::scoped_lock lock(breakServiceMutex);
	breakService = nullptr;
#endif
}

void Signals::asyncWait() {
	if (g_game().getGameState() == GAME_STATE_SHUTDOWN) {
		return;
	}

	set.async_wait([this](std::error_code err, int signal) {
		if (err) {
			g_logger().error("[Signals::asyncWait] - "
			                 "Signal handling error: {}",
			                 err.message());
			return;
		}
		dispatchSignalHandler(signal);
		asyncWait();
	});
}

// On Windows this function does not need to be signal-safe,
// as it is called in a new thread.
// https://github.com/otland/forgottenserver/pull/2473
void Signals::dispatchSignalHandler(int signal) {
	if (g_game().getGameState() == GAME_STATE_SHUTDOWN) {
		return;
	}

	switch (signal) {
		case SIGINT: // Shuts the server down
			g_dispatcher().addEvent(sigintHandler, __FUNCTION__);
			break;
		case SIGTERM: // Shuts the server down
			g_dispatcher().addEvent(sigtermHandler, __FUNCTION__);
			break;
#ifndef _WIN32
		case SIGHUP: // Reload config/data
			g_dispatcher().addEvent(sighupHandler, __FUNCTION__);
			break;
		case SIGUSR1: // Saves game state
			g_dispatcher().addEvent(sigusr1Handler, __FUNCTION__);
			break;
#else
		case SIGBREAK: // Shuts the server down
			g_dispatcher().addEvent(sigbreakHandler, __FUNCTION__);
			break;
#endif
		default:
			break;
	}
}

#ifdef _WIN32
void Signals::breakSignalHandler(int signal) {
	// Thread created by Windows for the console event.
	// The runtime resets the handler before each call; without this, a second
	// Ctrl+Break would kill the process in the middle of the save.
	::signal(SIGBREAK, breakSignalHandler);

	{
		std::scoped_lock lock(breakServiceMutex);
		if (breakService) {
			breakService->post([signal] { dispatchSignalHandler(signal); });
		}
	}

	// Never return: the main thread tears the services down and ends the process.
	while (true) {
		std::this_thread::sleep_for(std::chrono::hours(1));
	}
}
#endif

void Signals::sigbreakHandler() {
	// Dispatcher thread
	g_logger().info("SIGBREAK received, shutting game server down...");
	g_game().setGameState(GAME_STATE_SHUTDOWN);
}

void Signals::sigtermHandler() {
	// Dispatcher thread
	g_logger().info("SIGTERM received, shutting game server down...");
	g_game().setGameState(GAME_STATE_SHUTDOWN);
}

void Signals::sigusr1Handler() {
	// Dispatcher thread
	g_logger().info("SIGUSR1 received, saving the game state...");
	g_globalEvents().save();
	g_saveManager().scheduleAll();
}

void Signals::sighupHandler() {
	// Dispatcher thread
	g_logger().info("SIGHUP received, reloading config files...");

	g_configManager().reload();
	g_logger().info("Reloaded config");

	g_game().raids.reload();
	g_game().raids.startup();
	g_logger().info("Reloaded raids");

	// The same path as /reload items, which also registers the NPC prices again.
	GameReload::init(Reload_t::RELOAD_TYPE_ITEMS);

	g_game().mounts->reload();
	g_logger().info("Reloaded mounts");

	g_events().loadFromXml();
	g_logger().info("Reloaded events");

	g_chat().load();
	g_logger().info("Reloaded chatchannels");

	g_luaEnvironment().loadFile(g_configManager().getString(CORE_DIRECTORY) + "/core.lua", "core.lua");
	g_logger().info("Reloaded core.lua");

	lua_gc(g_luaEnvironment().getLuaState(), LUA_GCCOLLECT, 0);
}

void Signals::sigintHandler() {
	// Dispatcher thread
	g_logger().info("SIGINT received, shutting game server down...");
	g_game().setGameState(GAME_STATE_SHUTDOWN);
}
