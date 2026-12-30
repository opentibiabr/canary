/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/events/creature_event_functions.hpp"
#include "lua/functions/events/global_event_functions.hpp"
#include "lua/functions/events/move_event_functions.hpp"

#include "injection_fixture.hpp"

#include <gtest/gtest.h>

// Runs the type() of the three events that have one, with the real functions.
class EventTypeFunctionsTest : public ::testing::TestWithParam<std::pair<const char*, const char*>> {
protected:
	void SetUp() override {
		m_state.reset(luaL_newstate());
		ASSERT_NE(nullptr, m_state);
		luaL_openlibs(m_state.get());
		CreatureEventFunctions::init(m_state.get());
		GlobalEventFunctions::init(m_state.get());
		MoveEventFunctions::init(m_state.get());
	}

	std::string run(const std::string &source) {
		if (luaL_dostring(m_state.get(), source.c_str()) != 0) {
			return std::string("error: ") + lua_tostring(m_state.get(), -1);
		}
		const std::string result = lua_tostring(m_state.get(), -1);
		lua_settop(m_state.get(), 0);
		return result;
	}

	InMemoryLogger &logger() const {
		return m_injection.logger();
	}

private:
	InjectionFixture m_injection;
	std::unique_ptr<lua_State, decltype(&lua_close)> m_state { nullptr, &lua_close };
};

TEST_P(EventTypeFunctionsTest, OnlyAKnownTypeIsAccepted) {
	const auto &[create, known] = GetParam();
	EXPECT_EQ("true", run(fmt::format("return tostring({}:type('{}'))", create, known)));

	const auto &log = logger();
	EXPECT_EQ("false", run(fmt::format("return tostring({}:type('wrongName'))", create)));
	ASSERT_EQ(1U, log.logCount());
	const auto [level, message] = log.getLogEntry(0);
	EXPECT_EQ("error", level);
	EXPECT_NE(std::string::npos, message.find("wrongName")) << message;
}

INSTANTIATE_TEST_SUITE_P(
	Events, EventTypeFunctionsTest,
	::testing::Values(
		std::pair { "CreatureEvent('Test')", "login" },
		std::pair { "GlobalEvent('Test')", "startup" },
		std::pair { "MoveEvent()", "stepin" }
	)
);
