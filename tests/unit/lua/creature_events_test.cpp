/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creatureevent.hpp"

#include "creatures/players/player.hpp"

#include <gtest/gtest.h>

namespace {
	void registerLoaded(CreatureEvents &events, const std::string &name, CreatureEventType_t type) {
		const auto event = std::make_shared<CreatureEvent>();
		event->setName(name);
		event->setEventType(type);
		event->setLoaded(true);
		ASSERT_TRUE(events.registerLuaEvent(event));
	}
}

// Clearing keeps the events in the map without their script. A reload that does not register one of them
// again must not refuse the logins, the logouts and the advances of everyone.
TEST(CreatureEventsTest, EventsLeftUnloadedByAReloadDoNotRefuseThePlayer) {
	CreatureEvents events;
	registerLoaded(events, "Login", CREATURE_EVENT_LOGIN);
	registerLoaded(events, "Logout", CREATURE_EVENT_LOGOUT);
	registerLoaded(events, "Advance", CREATURE_EVENT_ADVANCE);

	events.clear();

	EXPECT_TRUE(events.playerLogin(nullptr));
	EXPECT_TRUE(events.playerLogout(nullptr));
	EXPECT_TRUE(events.playerAdvance(nullptr, SKILL_LEVEL, 1, 2));
}

TEST(CreatureEventsTest, AnEventRegisteredAgainAfterAReloadIsLoaded) {
	CreatureEvents events;
	registerLoaded(events, "Login", CREATURE_EVENT_LOGIN);
	events.clear();
	EXPECT_EQ(nullptr, events.getEventByName("Login"));

	const auto again = std::make_shared<CreatureEvent>();
	again->setName("Login");
	again->setEventType(CREATURE_EVENT_LOGIN);
	again->setLoaded(true);
	events.registerLuaEvent(again);

	EXPECT_NE(nullptr, events.getEventByName("Login"));
}
