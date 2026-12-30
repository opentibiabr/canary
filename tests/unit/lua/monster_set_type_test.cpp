/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "lua/functions/creatures/creature_functions.hpp"
#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <gtest/gtest.h>
#endif

template <>
struct LuaUserdataTraits<Monster> {
	static constexpr std::string_view name = "Monster";
};

TEST(MonsterSetTypeTest, AnUnknownNameIsRefusedAndKeepsTheMonster) {
	const std::unique_ptr<lua_State, decltype(&lua_close)> state { luaL_newstate(), &lua_close };
	lua_State* L = state.get();
	CreatureFunctions::init(L);
	const auto type = std::make_shared<MonsterType>("set type target");
	const auto monster = std::make_shared<Monster>(type);

	lua_getglobal(L, "Monster");
	lua_getfield(L, -1, "setType");
	Lua::pushSharedUserdata<Monster>(L, monster);
	lua_pushstring(L, "no monster has this name");

	ASSERT_EQ(lua_pcall(L, 2, 1, 0), 0) << lua_tostring(L, -1);
	ASSERT_TRUE(lua_isboolean(L, -1));
	EXPECT_FALSE(lua_toboolean(L, -1));
	EXPECT_EQ("set type target", monster->getName());
}
