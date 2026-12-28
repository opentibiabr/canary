/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2023 OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <gtest/gtest.h>
#endif

class LuaShellAccessTest : public ::testing::Test {
protected:
	void SetUp() override {
		L = luaL_newstate();
		ASSERT_NE(L, nullptr);
		luaL_openlibs(L);
		Lua::closeShellAccess(L);
	}
	void TearDown() override {
		lua_close(L);
	}
	bool holds(const char* expression) {
		const std::string source = std::string("return ") + expression;
		if (luaL_dostring(L, source.c_str()) != LUA_OK) {
			ADD_FAILURE() << lua_tostring(L, -1);
			lua_pop(L, 1);
			return false;
		}
		const bool result = lua_toboolean(L, -1);
		lua_pop(L, 1);
		return result;
	}
	lua_State* L = nullptr;
};

TEST_F(LuaShellAccessTest, ScriptsCannotStartPrograms) {
	EXPECT_TRUE(holds("os.execute == nil"));
	EXPECT_TRUE(holds("io.popen == nil"));
	EXPECT_TRUE(holds("os.exit == nil"));
	EXPECT_TRUE(holds("package.loaded.os.execute == nil"));
}

TEST_F(LuaShellAccessTest, ScriptsCannotLoadNativeCode) {
	EXPECT_TRUE(holds("package.loadlib == nil"));
	EXPECT_TRUE(holds("package.cpath == ''"));
	EXPECT_TRUE(holds("not pcall(require, 'ffi')"));
	EXPECT_TRUE(holds("#(package.searchers or package.loaders) == 2"));
	EXPECT_TRUE(holds("(function() package.cpath = './?.so' local ok, err = pcall(require, 'no_such_native_module') return not ok and not err:find('%.so') end)()"));
}

TEST_F(LuaShellAccessTest, ScriptsKeepFilesClockAndLuaModules) {
	EXPECT_TRUE(holds("type(io.open) == 'function'"));
	EXPECT_TRUE(holds("type(os.time) == 'function' and type(os.date) == 'function' and type(os.clock) == 'function'"));
	EXPECT_TRUE(holds("type(require) == 'function' and type(dofile) == 'function'"));
	EXPECT_TRUE(holds("type(debug.traceback) == 'function'"));
}

TEST_F(LuaShellAccessTest, ClosingTwiceLeavesTheStackAlone) {
	Lua::closeShellAccess(L);
	EXPECT_TRUE(holds("os.execute == nil and package.cpath == ''"));
	EXPECT_EQ(lua_gettop(L), 0);
}
