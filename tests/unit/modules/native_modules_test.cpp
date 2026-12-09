/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "modules_native/native_modules.hpp"

#include <stdexcept>

#include "lua/functions/lua_functions_loader.hpp"

namespace {
	std::vector<std::string> trace;

	void addModuleA(ModuleContext &context) {
		context.onStartup([] { trace.emplace_back("start:a"); });
		context.onShutdown([] { trace.emplace_back("stop:a"); });
	}

	void addModuleB(ModuleContext &context) {
		context.onStartup([] { trace.emplace_back("start:b"); });
		context.onShutdown([] { trace.emplace_back("stop:b"); });
	}

	void addModuleThrowingStartup(ModuleContext &context) {
		context.onStartup([] {
			trace.emplace_back("start:t");
			throw std::runtime_error("startup failure");
		});
		context.onShutdown([] { trace.emplace_back("stop:t"); });
	}

	void addModuleWithoutCallbacks(ModuleContext &) { }

	void addModuleWithLuaTable(ModuleContext &context) {
		context.onLuaInit([](lua_State* L) {
			Lua::registerTable(L, "NativeModuleTest");
			Lua::registerVariable(L, "NativeModuleTest", "answer", 42);
		});
	}

	class NativeModulesTest : public ::testing::Test {
	protected:
		void SetUp() override {
			trace.clear();
		}
	};
}

TEST_F(NativeModulesTest, EntryPointRunsOnAddAndNamesAreKept) {
	NativeModules modules;
	modules.add("mod-a", [](ModuleContext &context) {
		trace.emplace_back("entry:" + context.name());
	});
	modules.add("mod-b", &addModuleWithoutCallbacks);

	EXPECT_EQ(modules.size(), std::size_t { 2 });
	EXPECT_EQ(modules.names(), (std::vector<std::string> { "mod-a", "mod-b" }));
	EXPECT_EQ(trace, (std::vector<std::string> { "entry:mod-a" }));
}

TEST_F(NativeModulesTest, StartupInOrderShutdownInReverseOrder) {
	NativeModules modules;
	modules.add("a", &addModuleA);
	modules.add("b", &addModuleB);

	modules.runStartup();
	modules.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:b", "stop:b", "stop:a" }));
}

TEST_F(NativeModulesTest, StartupAndShutdownRunOnce) {
	NativeModules modules;
	modules.add("a", &addModuleA);

	modules.runStartup();
	modules.runStartup();
	modules.runShutdown();
	modules.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "stop:a" }));
}

TEST_F(NativeModulesTest, ThrowingStartupStopsLaterModulesAndSkipsTheirShutdown) {
	NativeModules modules;
	modules.add("a", &addModuleA);
	modules.add("t", &addModuleThrowingStartup);
	modules.add("b", &addModuleB);

	EXPECT_THROW(modules.runStartup(), std::runtime_error);
	modules.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:t", "stop:t", "stop:a" }));
}

TEST_F(NativeModulesTest, ShutdownWithoutStartupOnlyReleasesCallbacks) {
	NativeModules modules;
	modules.add("a", &addModuleA);

	modules.runShutdown();
	modules.runStartup();

	EXPECT_TRUE(trace.empty());
}

TEST_F(NativeModulesTest, ModuleWithoutCallbacks) {
	NativeModules modules;
	modules.add("empty", &addModuleWithoutCallbacks);

	modules.runStartup();
	modules.runLuaInit(nullptr);
	modules.runShutdown();

	EXPECT_EQ(modules.size(), std::size_t { 1 });
	EXPECT_TRUE(trace.empty());
}

TEST_F(NativeModulesTest, LuaInitRegistersTableOnTheGivenState) {
	NativeModules modules;
	modules.add("lua", &addModuleWithLuaTable);

	std::unique_ptr<lua_State, decltype(&lua_close)> state { luaL_newstate(), &lua_close };
	ASSERT_NE(state, nullptr);
	lua_State* L = state.get();

	modules.runLuaInit(L);

	lua_getglobal(L, "NativeModuleTest");
	ASSERT_TRUE(lua_istable(L, -1));
	lua_getfield(L, -1, "answer");
	EXPECT_EQ(lua_tointeger(L, -1), 42);
	lua_pop(L, 2);
}

TEST_F(NativeModulesTest, ThrowingShutdownCallbackDoesNotStopTheOthers) {
	NativeModules modules;
	modules.add("a", &addModuleA);
	modules.add("throws", [](ModuleContext &context) {
		context.onShutdown([] {
			trace.emplace_back("stop:throws");
			throw std::runtime_error("shutdown failure");
		});
		context.onShutdown([] {
			trace.emplace_back("stop:throws-int");
			throw 7;
		});
		context.subscribe<EventCallback_t::playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			return true;
		});
	});
	modules.add("b", &addModuleB);

	modules.runStartup();
	EXPECT_NO_THROW(modules.runShutdown());

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:b", "stop:b", "stop:throws", "stop:throws-int", "stop:a" }));
	EXPECT_TRUE(NativeSubscribers<EventCallback_t::playerOnLoginComplete>::list.empty());
}
