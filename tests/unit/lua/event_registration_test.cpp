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

#include "injection_fixture.hpp"

#include <gtest/gtest.h>

// Runs small scripts with the real functions of the creature and the global events.
class EventRegistrationTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_state.reset(luaL_newstate());
		ASSERT_NE(nullptr, m_state);
		luaL_openlibs(m_state.get());
		CreatureEventFunctions::init(m_state.get());
		GlobalEventFunctions::init(m_state.get());
	}

	std::string run(const std::string &source) {
		if (luaL_dostring(m_state.get(), source.c_str()) != 0) {
			return std::string("error: ") + lua_tostring(m_state.get(), -1);
		}
		const std::string result = lua_tostring(m_state.get(), -1);
		lua_settop(m_state.get(), 0);
		return result;
	}

private:
	InjectionFixture m_injection;
	std::unique_ptr<lua_State, decltype(&lua_close)> m_state { nullptr, &lua_close };
};

// A login event without its function would refuse every player.
TEST_F(EventRegistrationTest, AnEventWithoutAFunctionIsNotRegistered) {
	EXPECT_EQ("false false", run("local e = CreatureEvent('NoFunction') e:type('login') return tostring(e:onLogin(nil)) .. ' ' .. tostring(e:register())"));
	EXPECT_EQ("false false", run("local e = GlobalEvent('NoFunction') e:type('startup') return tostring(e:onStartup(nil)) .. ' ' .. tostring(e:register())"));
}

TEST_F(EventRegistrationTest, OnlyAValidTimeIsAccepted) {
	EXPECT_EQ("true", run("return tostring(GlobalEvent('Time'):time('06:30:00'))"));
	for (const std::string time : { "", "abc", "24:00", "06:60:00", "06:00:60" }) {
		EXPECT_EQ("false", run(fmt::format("return tostring(GlobalEvent('Time'):time('{}'))", time))) << time;
	}
}
