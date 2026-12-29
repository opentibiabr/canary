/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/creatures_definitions.hpp"
#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <gtest/gtest.h>
	#include <string>
#endif

class LuaFunctionsLoaderTest : public ::testing::Test {
protected:
	void SetUp() override {
		L = luaL_newstate();
		ASSERT_NE(L, nullptr);
		luaL_openlibs(L);
	}

	void TearDown() override {
		lua_close(L);
	}

	void pushObject(const std::string &className) const {
		lua_newuserdata(L, 1);
		Lua::setMetatable(L, -1, className);
	}

	lua_State* L = nullptr;
};

TEST_F(LuaFunctionsLoaderTest, OutfitTableKeepsTheAttachedEffects) {
	Outfit_t outfit;
	outfit.lookType = 128;
	outfit.lookWing = 11;
	outfit.lookAura = 12;
	outfit.lookEffect = 13;
	outfit.lookShader = 14;

	Lua::pushOutfit(L, outfit);
	const Outfit_t result = Lua::getOutfit(L, 1);

	EXPECT_EQ(128, result.lookType);
	EXPECT_EQ(11, result.lookWing);
	EXPECT_EQ(12, result.lookAura);
	EXPECT_EQ(13, result.lookEffect);
	EXPECT_EQ(14, result.lookShader);
	EXPECT_EQ(1, lua_gettop(L));
}

TEST_F(LuaFunctionsLoaderTest, ShaderDoesNotSetTheWing) {
	ASSERT_EQ(0, luaL_dostring(L, "return { lookType = 128, lookShader = 14 }"));

	const Outfit_t outfit = Lua::getOutfit(L, 1);

	EXPECT_EQ(0, outfit.lookWing);
	EXPECT_EQ(14, outfit.lookShader);
}

TEST_F(LuaFunctionsLoaderTest, FileIsNotAnObjectOfTheServer) {
	ASSERT_EQ(0, luaL_dostring(L, "return io.stdout"));

	EXPECT_FALSE(Lua::checkMetatableInheritance(L, 1, "Creature"));
	EXPECT_EQ(1, lua_gettop(L));
}

TEST_F(LuaFunctionsLoaderTest, InheritedClassesAreFound) {
	Lua::registerClass(L, "Creature", "");
	Lua::registerClass(L, "Player", "Creature");
	Lua::registerClass(L, "Item", "");
	pushObject("Player");
	const int player = lua_gettop(L);

	EXPECT_TRUE(Lua::checkMetatableInheritance(L, player, "Player"));
	EXPECT_TRUE(Lua::checkMetatableInheritance(L, player, "Creature"));
	EXPECT_FALSE(Lua::checkMetatableInheritance(L, player, "Item"));
	EXPECT_EQ(player, lua_gettop(L));
}
