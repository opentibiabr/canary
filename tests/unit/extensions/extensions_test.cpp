/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "extensions/extensions.hpp"

#include <stdexcept>

#include "lua/functions/lua_functions_loader.hpp"

namespace {
	std::vector<std::string> trace;

	void addExtensionA(ExtensionContext &context) {
		context.onStartup([] { trace.emplace_back("start:a"); });
		context.onShutdown([] { trace.emplace_back("stop:a"); });
	}

	void addExtensionB(ExtensionContext &context) {
		context.onStartup([] { trace.emplace_back("start:b"); });
		context.onShutdown([] { trace.emplace_back("stop:b"); });
	}

	void addExtensionThrowingStartup(ExtensionContext &context) {
		context.onStartup([] {
			trace.emplace_back("start:t");
			throw std::runtime_error("startup failure");
		});
		context.onShutdown([] { trace.emplace_back("stop:t"); });
	}

	void addExtensionWithoutCallbacks(ExtensionContext &) { }

	void addExtensionWithLuaTable(ExtensionContext &context) {
		context.onLuaInit([](lua_State* L) {
			Lua::registerTable(L, "ExtensionTest");
			Lua::registerVariable(L, "ExtensionTest", "answer", 42);
		});
	}

	class ExtensionsTest : public ::testing::Test {
	protected:
		void SetUp() override {
			trace.clear();
		}
	};
}

TEST_F(ExtensionsTest, EntryPointRunsOnAddAndNamesAreKept) {
	Extensions extensions;
	extensions.add("mod-a", [](ExtensionContext &context) {
		trace.emplace_back("entry:" + context.name());
	});
	extensions.add("mod-b", &addExtensionWithoutCallbacks);

	EXPECT_EQ(extensions.size(), std::size_t { 2 });
	EXPECT_EQ(extensions.names(), (std::vector<std::string> { "mod-a", "mod-b" }));
	EXPECT_EQ(trace, (std::vector<std::string> { "entry:mod-a" }));
}

TEST_F(ExtensionsTest, StartupInOrderShutdownInReverseOrder) {
	Extensions extensions;
	extensions.add("a", &addExtensionA);
	extensions.add("b", &addExtensionB);

	extensions.runStartup();
	extensions.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:b", "stop:b", "stop:a" }));
}

TEST_F(ExtensionsTest, StartupAndShutdownRunOnce) {
	Extensions extensions;
	extensions.add("a", &addExtensionA);

	extensions.runStartup();
	extensions.runStartup();
	extensions.runShutdown();
	extensions.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "stop:a" }));
}

TEST_F(ExtensionsTest, ThrowingStartupStopsLaterExtensionsAndSkipsTheirShutdown) {
	Extensions extensions;
	extensions.add("a", &addExtensionA);
	extensions.add("t", &addExtensionThrowingStartup);
	extensions.add("b", &addExtensionB);

	EXPECT_THROW(extensions.runStartup(), std::runtime_error);
	extensions.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:t", "stop:t", "stop:a" }));
}

TEST_F(ExtensionsTest, ShutdownFromInsideStartupKeepsTheRunningCallback) {
	static Extensions* registry = nullptr;
	Extensions extensions;
	registry = &extensions;
	extensions.add("a", &addExtensionA);
	extensions.add("s", [](ExtensionContext &context) {
		// The captured string lives in the std::function: it must still be valid after runShutdown().
		context.onStartup([label = std::string("after:s")] {
			trace.emplace_back("start:s");
			registry->runShutdown();
			trace.emplace_back(label);
		});
		context.onShutdown([] { trace.emplace_back("stop:s"); });
	});
	extensions.add("b", &addExtensionB);

	extensions.runStartup();
	extensions.runShutdown();

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:s", "stop:s", "stop:a", "after:s" }));
	registry = nullptr;
}

TEST_F(ExtensionsTest, ShutdownWithoutStartupOnlyReleasesCallbacks) {
	Extensions extensions;
	extensions.add("a", &addExtensionA);

	extensions.runShutdown();
	extensions.runStartup();

	EXPECT_TRUE(trace.empty());
}

TEST_F(ExtensionsTest, ExtensionWithoutCallbacks) {
	Extensions extensions;
	extensions.add("empty", &addExtensionWithoutCallbacks);

	extensions.runStartup();
	extensions.runLuaInit(nullptr);
	extensions.runShutdown();

	EXPECT_EQ(extensions.size(), std::size_t { 1 });
	EXPECT_TRUE(trace.empty());
}

TEST_F(ExtensionsTest, LuaInitRegistersTableOnTheGivenState) {
	Extensions extensions;
	extensions.add("lua", &addExtensionWithLuaTable);

	std::unique_ptr<lua_State, decltype(&lua_close)> state { luaL_newstate(), &lua_close };
	ASSERT_NE(state, nullptr);
	lua_State* L = state.get();

	extensions.runLuaInit(L);

	lua_getglobal(L, "ExtensionTest");
	ASSERT_TRUE(lua_istable(L, -1));
	lua_getfield(L, -1, "answer");
	EXPECT_EQ(lua_tointeger(L, -1), 42);
	lua_pop(L, 2);
}

TEST_F(ExtensionsTest, ThrowingShutdownCallbackDoesNotStopTheOthers) {
	Extensions extensions;
	extensions.add("a", &addExtensionA);
	extensions.add("throws", [](ExtensionContext &context) {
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
	extensions.add("b", &addExtensionB);

	extensions.runStartup();
	EXPECT_NO_THROW(extensions.runShutdown());

	EXPECT_EQ(trace, (std::vector<std::string> { "start:a", "start:b", "stop:b", "stop:throws", "stop:throws-int", "stop:a" }));
	EXPECT_TRUE(NativeSubscribers<EventCallback_t::playerOnLoginComplete>::list.empty());
}
