/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/callbacks/event_callback.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/luascript.hpp"
#include "extensions/extensions.hpp"

#include <stdexcept>

namespace {
	using enum EventCallback_t;

	std::vector<std::string> trace;
	Extensions* activeExtensions = nullptr;

	// Stands in for a Lua callback: records the call instead of running a function.
	struct RecordingScriptInterface final : LuaScriptInterface {
		std::unique_ptr<lua_State, decltype(&lua_close)> state { luaL_newstate(), &lua_close };

		RecordingScriptInterface() :
			LuaScriptInterface("native-event-subscribers-test") { }

		lua_State* getLuaState() override {
			return state.get();
		}
		bool pushFunction(int32_t) const override {
			return true;
		}
		bool callFunction(int params) const override {
			trace.emplace_back("lua");
			lua_pop(state.get(), params);
			Lua::resetScriptEnv();
			return true;
		}
	};

	class NativeEventSubscribersTest : public ::testing::Test {
	protected:
		void SetUp() override {
			trace.clear();
			g_callbacks().clear();
			activeExtensions = &extensions;
		}
		void TearDown() override {
			activeExtensions = nullptr;
			extensions.runShutdown();
			g_callbacks().clear();
		}

		Extensions extensions;
		const std::shared_ptr<Player> player;
		const std::shared_ptr<Creature> target;
	};
}

TEST_F(NativeEventSubscribersTest, SubscriberIsCalledAndReleasedAtShutdown) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("cpp");
			return true;
		});
	});

	g_callbacks().executeCallback<playerOnLoginComplete>(player);
	EXPECT_EQ(trace, (std::vector<std::string> { "cpp" }));

	extensions.runShutdown();
	EXPECT_TRUE(NativeSubscribers<playerOnLoginComplete>::list.empty());

	g_callbacks().executeCallback<playerOnLoginComplete>(player);
	EXPECT_EQ(trace.size(), std::size_t { 1 });
}

TEST_F(NativeEventSubscribersTest, NoSubscriberNoCall) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("login");
			return true;
		});
	});

	uint64_t exp = 100;
	uint64_t rawExp = 100;
	g_callbacks().executeCallback<playerOnGainExperience>(player, target, std::ref(exp), std::ref(rawExp));

	EXPECT_TRUE(trace.empty());
	EXPECT_EQ(exp, uint64_t { 100 });
}

TEST_F(NativeEventSubscribersTest, ReferenceArgumentIsModified) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnGainExperience>([](const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, uint64_t &exp, uint64_t &) {
			exp *= 2;
			return true;
		});
	});

	uint64_t exp = 100;
	uint64_t rawExp = 100;
	g_callbacks().executeCallback<playerOnGainExperience>(player, target, std::ref(exp), std::ref(rawExp));

	EXPECT_EQ(exp, uint64_t { 200 });
	EXPECT_EQ(rawExp, uint64_t { 100 });
}

TEST_F(NativeEventSubscribersTest, RefusalStopsCheckAndDispatch) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("first");
			return false;
		});
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("second");
			return true;
		});
	});

	EXPECT_FALSE(g_callbacks().checkCallback<playerOnLoginComplete>(player));
	EXPECT_EQ(g_callbacks().dispatchReturnValue<playerOnLoginComplete>(player), RETURNVALUE_NOTPOSSIBLE);
	EXPECT_EQ(trace, (std::vector<std::string> { "first", "first" }));

	trace.clear();
	g_callbacks().executeCallback<playerOnLoginComplete>(player);
	EXPECT_EQ(trace, (std::vector<std::string> { "first", "second" }));
}

TEST_F(NativeEventSubscribersTest, LuaCallbacksRunFirst) {
	RecordingScriptInterface iface;
	auto callback = std::make_shared<EventCallback>("native-event-subscribers-test", false, &iface);
	callback->setType(playerOnLoginComplete);
	callback->setScriptId(1);
	g_callbacks().addCallback(callback);

	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("cpp");
			return true;
		});
	});

	g_callbacks().executeCallback<playerOnLoginComplete>(player);

	EXPECT_EQ(trace, (std::vector<std::string> { "lua", "cpp" }));
	g_callbacks().clear();
}

TEST_F(NativeEventSubscribersTest, OldStyleCallSiteRunsOnlyLua) {
	RecordingScriptInterface iface;
	auto callback = std::make_shared<EventCallback>("native-event-subscribers-test", false, &iface);
	callback->setType(playerOnLoginComplete);
	callback->setScriptId(1);
	g_callbacks().addCallback(callback);

	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("cpp");
			return true;
		});
	});

	g_callbacks().executeCallback(playerOnLoginComplete, player);

	EXPECT_EQ(trace, (std::vector<std::string> { "lua" }));
	g_callbacks().clear();
}

TEST_F(NativeEventSubscribersTest, ThrowingSubscriberIsCaughtAndRefusesChecks) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) -> bool {
			trace.emplace_back("throw");
			throw std::runtime_error("subscriber failure");
		});
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) -> bool {
			trace.emplace_back("throw-int");
			throw 7;
		});
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("next");
			return true;
		});
	});

	EXPECT_NO_THROW(g_callbacks().executeCallback<playerOnLoginComplete>(player));
	// executeCallback ignores results, so every subscriber runs; a check stops at the first (throwing) refusal.
	EXPECT_FALSE(g_callbacks().checkCallback<playerOnLoginComplete>(player));
	EXPECT_EQ(g_callbacks().dispatchReturnValue<playerOnLoginComplete>(player), RETURNVALUE_NOTPOSSIBLE);
	EXPECT_EQ(trace, (std::vector<std::string> { "throw", "throw-int", "next", "throw", "throw" }));
}

TEST_F(NativeEventSubscribersTest, ShutdownDuringDispatchStopsAndReleasesAfterwards) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("first");
			activeExtensions->runShutdown();
			// The running subscriber is still alive while it returns.
			trace.emplace_back(NativeSubscribers<playerOnLoginComplete>::list.empty() ? "released" : "kept");
			return true;
		});
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("second");
			return true;
		});
	});
	extensions.runStartup();

	EXPECT_TRUE(g_callbacks().checkCallback<playerOnLoginComplete>(player));
	EXPECT_EQ(trace, (std::vector<std::string> { "first", "kept" }));
	EXPECT_TRUE(NativeSubscribers<playerOnLoginComplete>::list.empty());

	g_callbacks().executeCallback<playerOnLoginComplete>(player);
	EXPECT_EQ(trace.size(), std::size_t { 2 });
}

TEST_F(NativeEventSubscribersTest, ShutdownDuringNotifyStopsAndReleasesAfterwards) {
	extensions.add("test", [](ExtensionContext &context) {
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("first");
			activeExtensions->runShutdown();
			return false;
		});
		context.subscribe<playerOnLoginComplete>([](const std::shared_ptr<Player> &) {
			trace.emplace_back("second");
			return true;
		});
	});

	g_callbacks().executeCallback<playerOnLoginComplete>(player);
	EXPECT_EQ(trace, (std::vector<std::string> { "first" }));
	EXPECT_TRUE(NativeSubscribers<playerOnLoginComplete>::list.empty());
}
