/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

// A minimal native module. It shows each piece once: the entry point, the
// lifecycle callbacks, a notify event, an event with reference arguments, a Lua
// binding registered from C++, a module script (data/scripts) and a config read.

#include "modules_native/native_modules.hpp"

#include "config/configmanager.hpp"
#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <string>
#endif

namespace {
	constexpr auto kDefaultGreeting = "Hello from mod-example";

	// Module-owned state. Every callback below runs on the dispatcher thread.
	struct Stats {
		uint64_t logins = 0;
		uint64_t experience = 0;
		std::string greeting = kDefaultGreeting;
	};
	Stats stats;

	// Reads the optional key modExampleGreeting from config.lua in a private Lua
	// state, so the module needs no entry in ConfigManager.
	std::string readGreeting() {
		std::string greeting = kDefaultGreeting;
		lua_State* L = luaL_newstate();
		if (!L) {
			return greeting;
		}
		// The same libraries ConfigManager opens, so config.lua may use string, math, os, ...
		luaL_openlibs(L);
		if (luaL_dofile(L, g_configManager().getConfigFileLua().c_str()) == 0) {
			lua_getglobal(L, "modExampleGreeting");
			if (lua_type(L, -1) == LUA_TSTRING) {
				greeting = lua_tostring(L, -1);
			}
			lua_pop(L, 1);
		}
		lua_close(L);
		return greeting;
	}

	// ModExample.getStats() -> { logins = n, experience = n, greeting = "..." }
	int luaModExampleGetStats(lua_State* L) {
		lua_createtable(L, 0, 3);
		Lua::setField(L, "logins", static_cast<lua_Number>(stats.logins));
		Lua::setField(L, "experience", static_cast<lua_Number>(stats.experience));
		Lua::setField(L, "greeting", stats.greeting);
		return 1;
	}
}

void AddModule_mod_example(ModuleContext &context) {
	context.onStartup([] {
		stats.greeting = readGreeting();
		g_logger().info("[mod-example] started, greeting: \"{}\"", stats.greeting);
	});

	context.onLuaInit([](lua_State* L) {
		Lua::registerTable(L, "ModExample");
		Lua::registerMethod(L, "ModExample", "getStats", luaModExampleGetStats);
	});

	context.subscribe<EventCallback_t::playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
		++stats.logins;
		return true;
	});

	// exp is a reference: a subscriber could change it; this one only reads it.
	context.subscribe<EventCallback_t::playerOnGainExperience>([](const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, uint64_t &exp, uint64_t &) {
		stats.experience += exp;
		return true;
	});

	context.onShutdown([] {
		g_logger().info("[mod-example] stopped: logins={}, experience={}", stats.logins, stats.experience);
	});
}
