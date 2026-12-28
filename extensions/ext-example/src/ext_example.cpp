/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

// A minimal extension. It shows each piece once: the entry point, the
// lifecycle callbacks, a notify event, an event with reference arguments, a Lua
// binding registered from C++, an extension script (data/scripts) and the
// extension's own config file.

#include "extensions/extensions.hpp"

#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <string>
#endif

namespace {
	constexpr auto kConfigFile = "extensions/ext-example/config.lua";
	constexpr auto kDefaultGreeting = "Hello from ext-example";

	// Extension-owned state. Every callback below runs on the dispatcher thread.
	struct Stats {
		uint64_t logins = 0;
		uint64_t experience = 0; // before bonuses, see the playerOnGainExperience subscriber
		std::string greeting = kDefaultGreeting;
	};
	Stats stats;

	// Reads `greeting` from the extension's own config.lua (relative to the
	// server's working directory) in a private Lua state. Without the file the
	// default is kept.
	std::string readGreeting() {
		std::string greeting = kDefaultGreeting;
		lua_State* L = luaL_newstate();
		if (!L) {
			return greeting;
		}
		luaL_openlibs(L);
		if (luaL_dofile(L, kConfigFile) == 0) {
			lua_getglobal(L, "greeting");
			if (lua_type(L, -1) == LUA_TSTRING) {
				greeting = lua_tostring(L, -1);
			}
			lua_pop(L, 1);
		}
		lua_close(L);
		return greeting;
	}

	// ExtExample.getStats() -> { logins = n, experience = n, greeting = "..." }
	int luaExtExampleGetStats(lua_State* L) {
		lua_createtable(L, 0, 3);
		Lua::setField(L, "logins", static_cast<lua_Number>(stats.logins));
		Lua::setField(L, "experience", static_cast<lua_Number>(stats.experience));
		Lua::setField(L, "greeting", stats.greeting);
		return 1;
	}
}

void AddExtension_ext_example(ExtensionContext &context) {
	context.onStartup([] {
		stats.greeting = readGreeting();
		g_logger().info("[ext-example] started, greeting: \"{}\"", stats.greeting);
	});

	context.onLuaInit([](lua_State* L) {
		Lua::registerTable(L, "ExtExample");
		Lua::registerMethod(L, "ExtExample", "getStats", luaExtExampleGetStats);
	});

	context.subscribe<EventCallback_t::playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
		++stats.logins;
		return true;
	});

	// exp is the experience before the bonuses (XP boost, stamina, base rate, hazard, ...), not the amount the
	// player receives. It is a reference: a subscriber could change it, and so the input of those bonuses; this
	// one only reads it.
	context.subscribe<EventCallback_t::playerOnGainExperience>([](const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, uint64_t &exp, uint64_t &) {
		stats.experience += exp;
		return true;
	});

	context.onShutdown([] {
		g_logger().info("[ext-example] stopped: logins={}, experience={}", stats.logins, stats.experience);
	});
}
