/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creatureevent.hpp"

#include "creatures/creatures_definitions.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"
#include "lua/functions/lua_functions_loader.hpp"

#include <gtest/gtest.h>

namespace {
	void registerLoaded(CreatureEvents &events, const std::string &name, CreatureEventType_t type) {
		const auto event = std::make_shared<CreatureEvent>();
		event->setName(name);
		events.changeEventType(event, type);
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
	events.changeEventType(again, CREATURE_EVENT_LOGIN);
	again->setLoaded(true);
	events.registerLuaEvent(again);

	EXPECT_NE(nullptr, events.getEventByName("Login"));
}

namespace {
	/// Takes every script environment that is free, as scripts that call each other do, and releases them at the end.
	class FullScriptStack {
	public:
		FullScriptStack() {
			while (Lua::reserveScriptEnv()) {
				++m_taken;
			}
		}
		~FullScriptStack() {
			for (int i = 0; i < m_taken; ++i) {
				Lua::resetScriptEnv();
			}
		}
		FullScriptStack(const FullScriptStack &) = delete;
		FullScriptStack &operator=(const FullScriptStack &) = delete;

		[[nodiscard]] int taken() const {
			return m_taken;
		}

	private:
		int m_taken = 0;
	};
}

// A refused call has nothing to release, so it must not reduce how many calls fit later.
TEST(ScriptEnvironmentTest, ARefusedCallDoesNotTakeAnEnvironment) {
	const InjectionFixture injection;
	const int available = FullScriptStack().taken();
	ASSERT_GT(available, 0);
	{
		const FullScriptStack full;
		for (int i = 0; i < 20; ++i) {
			EXPECT_FALSE(Lua::reserveScriptEnv());
		}
		EXPECT_NE(nullptr, Lua::getScriptEnv());
	}
	EXPECT_EQ(available, FullScriptStack().taken());
}

// A field or a condition can kill with no creature behind it, and the message of the limit shows the names.
TEST(CreatureEventsTest, TheCallLimitAcceptsADeathWithoutAKiller) {
	const InjectionFixture injection;
	const auto creature = std::make_shared<Monster>(std::make_shared<MonsterType>("Rat"));
	CreatureEvent event;
	event.setName("Limit");
	CombatDamage damage;
	damage.primary.value = -10;

	const FullScriptStack full;
	const auto &logger = injection.logger();
	EXPECT_FALSE(event.executeOnPrepareDeath(creature, nullptr, 10));
	EXPECT_FALSE(event.executeOnDeath(creature, nullptr, nullptr, nullptr, false, false));
	event.executeHealthChange(creature, nullptr, damage);
	event.executeManaChange(creature, nullptr, damage);

	EXPECT_EQ(-10, damage.primary.value);
	ASSERT_EQ(4U, logger.logCount());
	for (size_t i = 0; i < logger.logCount(); ++i) {
		const auto [level, message] = logger.getLogEntry(i);
		EXPECT_EQ("error", level);
		EXPECT_NE(std::string::npos, message.find(" nil ")) << message;
	}
}
