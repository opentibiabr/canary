/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creatureevent.hpp"
#include "lua/functions/events/creature_event_functions.hpp"
#include "lua/functions/events/global_event_functions.hpp"
#include "lua/global/globalevent.hpp"
#include "lua/scripts/scripts.hpp"

#include "injection_fixture.hpp"

#include <gtest/gtest.h>

// Runs small scripts with the real functions of the creature and the global events.
class EventRegistrationTest : public ::testing::Test {
protected:
	void SetUp() override {
		// The scripts keep the functions of the events. Each test has its own state, so they take the new one first.
		auto &scripts = g_scripts().getScriptInterface();
		ASSERT_TRUE(scripts.initState());
		m_state = scripts.getLuaState();
		luaL_openlibs(m_state);
		CreatureEventFunctions::init(m_state);
		GlobalEventFunctions::init(m_state);
	}

	void TearDown() override {
		g_creatureEvents().clear();
		g_globalEvents().clear();
	}

	std::string run(const std::string &source) const {
		if (luaL_dostring(m_state, source.c_str()) != 0) {
			return std::string("error: ") + lua_tostring(m_state, -1);
		}
		const std::string result = lua_tostring(m_state, -1);
		lua_settop(m_state, 0);
		return result;
	}

private:
	InjectionFixture m_injection;
	lua_State* m_state = nullptr;
};

// A login event without its function would refuse every player.
TEST_F(EventRegistrationTest, AnEventWithoutAFunctionIsNotRegistered) {
	EXPECT_EQ("false false", run("local e = CreatureEvent('NoFunction') e:type('login') return tostring(e:onLogin(nil)) .. ' ' .. tostring(e:register())"));
	EXPECT_EQ("false false", run("local e = GlobalEvent('NoFunction') e:type('startup') return tostring(e:onStartup(nil)) .. ' ' .. tostring(e:register())"));
}

TEST_F(EventRegistrationTest, AnEventWithItsFunctionIsRegistered) {
	EXPECT_EQ("true true", run("local e = CreatureEvent('Function') e:type('login') return tostring(e:onLogin(function() return true end)) .. ' ' .. tostring(e:register())"));
	EXPECT_EQ("true true", run("local e = GlobalEvent('Function') e:type('startup') return tostring(e:onStartup(function() return true end)) .. ' ' .. tostring(e:register())"));
}

TEST_F(EventRegistrationTest, OnlyAValidTimeIsAccepted) {
	EXPECT_EQ("true", run("return tostring(GlobalEvent('Time'):time('06:30:00'))"));
	for (const std::string time : { "", "abc", "24:00", "06:60:00", "06:00:60", "06:30abc" }) {
		EXPECT_EQ("false", run(fmt::format("return tostring(GlobalEvent('Time'):time('{}'))", time))) << time;
	}
}
