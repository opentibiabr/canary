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
#include "lua/scripts/scripts.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <memory>
	#include <string>
	#include <vector>
#endif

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

namespace {
	/// The interface only closes its state when it is destroyed, and the one of the server lives until the end of the process.
	struct InterfaceAccess : LuaScriptInterface {
		static void close(LuaScriptInterface &scripts) {
			(scripts.*(&InterfaceAccess::closeState))();
		}
	};

	constexpr auto PASS_ON = "return primaryDamage, primaryType, secondaryDamage, secondaryType";

	CombatDamage createDamage(int32_t primary, CombatType_t primaryType, int32_t secondary = 0, CombatType_t secondaryType = COMBAT_NONE) {
		CombatDamage damage;
		damage.primary.value = primary;
		damage.primary.type = primaryType;
		damage.secondary.value = secondary;
		damage.secondary.type = secondaryType;
		damage.origin = ORIGIN_SPELL;
		return damage;
	}

	void expectDamage(const CombatDamage &damage, int32_t primary, CombatType_t primaryType, int32_t secondary, CombatType_t secondaryType) {
		EXPECT_EQ(primary, damage.primary.value);
		EXPECT_EQ(primaryType, damage.primary.type);
		EXPECT_EQ(secondary, damage.secondary.value);
		EXPECT_EQ(secondaryType, damage.secondary.type);
	}
}

// Runs the scripts of the events in the interface that the server uses, with a Lua state of its own.
class HealthChangeEventTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		m_injection = std::make_unique<InjectionFixture>();
		m_logger = &m_injection->logger();
		m_creature = std::make_shared<Monster>(std::make_shared<MonsterType>("Rat"));

		m_lua = g_luaEnvironment().getLuaState();
		ASSERT_NE(nullptr, m_lua);
		luaL_openlibs(m_lua);
		Lua::registerClass(m_lua, "Monster", "");
		Lua::registerMetaMethod(m_lua, "Monster", "__gc", Lua::luaGarbageCollection);
		// The interface can have the state of another test, which is closed.
		ASSERT_TRUE(g_scripts().getScriptInterface().initState());
		m_luaStackSize = lua_gettop(m_lua);
		// The configuration is not loaded here, and creating the monster warns about it.
		m_logger->reset();
	}

	void TearDown() override {
		if (m_lua) {
			EXPECT_EQ(m_luaStackSize, lua_gettop(m_lua)) << "an event left something in the Lua stack";
			lua_gc(m_lua, LUA_GCCOLLECT, 0);
		}
		m_creature.reset();
		// The interface outlives the state that it uses, so it must forget it.
		const bool previousShutdown = LuaEnvironment::shuttingDown;
		LuaEnvironment::shuttingDown = true;
		InterfaceAccess::close(g_scripts().getScriptInterface());
		DI::setTestContainer(m_previousContainer);
		m_injection.reset();
		LuaEnvironment::shuttingDown = previousShutdown;
	}

	// Every script adds what it receives to the text "seen".
	void loadScript(CreatureEvent &event, const std::string &code) const {
		const std::string script = "return function(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin) "
								   "seen = (seen or '') .. table.concat({ primaryDamage, primaryType, secondaryDamage, secondaryType }, ' ') .. ';' "
			+ code + " end";
		ASSERT_EQ(0, luaL_dostring(m_lua, script.c_str())) << lua_tostring(m_lua, -1);
		event.setName("Test");
		ASSERT_TRUE(event.bindFunction());
		event.setLoaded(true);
	}

	[[nodiscard]] std::string takeSeen() const {
		lua_getglobal(m_lua, "seen");
		std::string seen = Lua::popString(m_lua);
		lua_pushnil(m_lua);
		lua_setglobal(m_lua, "seen");
		return seen;
	}

	[[nodiscard]] size_t countLogs(const std::string &level) const {
		return std::ranges::count_if(m_logger->logs, [&level](const auto &entry) {
			return entry.level == level;
		});
	}

	[[nodiscard]] const std::shared_ptr<Monster> &creature() const {
		return m_creature;
	}

	[[nodiscard]] InMemoryLogger &logger() const {
		return *m_logger;
	}

private:
	std::shared_ptr<Monster> m_creature;
	InMemoryLogger* m_logger = nullptr;
	di::extension::injector<>* m_previousContainer = nullptr;
	std::unique_ptr<InjectionFixture> m_injection;
	lua_State* m_lua = nullptr;
	int m_luaStackSize = 0;
};

TEST_F(HealthChangeEventTest, BothPartsOfTheDamageArePositiveInTheScript) {
	CreatureEvent event;
	loadScript(event, PASS_ON);
	auto damage = createDamage(-10, COMBAT_FIREDAMAGE, -3, COMBAT_ICEDAMAGE);

	event.executeHealthChange(creature(), nullptr, damage);

	EXPECT_EQ("10 1 3 9;", takeSeen());
	expectDamage(damage, -10, COMBAT_FIREDAMAGE, -3, COMBAT_ICEDAMAGE);
	EXPECT_TRUE(logger().logs.empty());
}

TEST_F(HealthChangeEventTest, HealingIsPositiveInTheScript) {
	CreatureEvent event;
	loadScript(event, PASS_ON);
	auto damage = createDamage(25, COMBAT_HEALING);

	event.executeHealthChange(creature(), nullptr, damage);

	EXPECT_EQ("25 7 0 255;", takeSeen());
	expectDamage(damage, 25, COMBAT_HEALING, 0, COMBAT_NONE);
	EXPECT_TRUE(logger().logs.empty());
}

TEST_F(HealthChangeEventTest, TheNextEventReceivesWhatThePreviousOneReturned) {
	CreatureEvent first;
	loadScript(first, "return primaryDamage * 2, primaryType, secondaryDamage + 1, secondaryType");
	CreatureEvent second;
	loadScript(second, PASS_ON);
	auto damage = createDamage(-10, COMBAT_FIREDAMAGE, -3, COMBAT_ICEDAMAGE);

	first.executeHealthChange(creature(), nullptr, damage);
	second.executeHealthChange(creature(), nullptr, damage);

	EXPECT_EQ("10 1 3 9;20 1 4 9;", takeSeen());
	expectDamage(damage, -20, COMBAT_FIREDAMAGE, -4, COMBAT_ICEDAMAGE);
	EXPECT_TRUE(logger().logs.empty());
}

TEST_F(HealthChangeEventTest, TheReturnedTypeTurnsDamageIntoHealing) {
	CreatureEvent first;
	loadScript(first, "return primaryDamage, 7, 0, secondaryType");
	CreatureEvent second;
	loadScript(second, PASS_ON);
	auto damage = createDamage(-10, COMBAT_FIREDAMAGE);

	first.executeHealthChange(creature(), nullptr, damage);
	second.executeHealthChange(creature(), nullptr, damage);

	EXPECT_EQ("10 1 0 255;10 7 0 255;", takeSeen());
	expectDamage(damage, 10, COMBAT_HEALING, 0, COMBAT_NONE);
}

TEST_F(HealthChangeEventTest, TheLowestAmountStaysInTheRange) {
	CreatureEvent event;
	loadScript(event, PASS_ON);
	auto damage = createDamage(std::numeric_limits<int32_t>::min(), COMBAT_FIREDAMAGE);

	event.executeHealthChange(creature(), nullptr, damage);

	EXPECT_EQ("2147483648 1 0 255;", takeSeen());
	expectDamage(damage, -std::numeric_limits<int32_t>::max(), COMBAT_FIREDAMAGE, 0, COMBAT_NONE);
}

TEST_F(HealthChangeEventTest, AWrongReturnWarnsOnceUntilTheScriptsAreReloaded) {
	struct WrongReturn {
		std::string code;
		int32_t primary;
		CombatType_t primaryType;
	};
	const std::vector<WrongReturn> wrongReturns {
		{ "", 0, COMBAT_PHYSICALDAMAGE },
		{ "return true", 0, COMBAT_PHYSICALDAMAGE },
		{ "return false", 0, COMBAT_PHYSICALDAMAGE },
		{ "return primaryDamage, primaryType", -10, COMBAT_FIREDAMAGE },
		{ "return 0 / 0, primaryType, 0, 0", 0, COMBAT_FIREDAMAGE },
		{ "return -primaryDamage, primaryType, 0, 0", -10, COMBAT_FIREDAMAGE },
	};

	for (const auto &wrong : wrongReturns) {
		SCOPED_TRACE(wrong.code);
		logger().reset();
		CreatureEvents events;
		const auto event = std::make_shared<CreatureEvent>();
		loadScript(*event, wrong.code);
		events.changeEventType(event, CREATURE_EVENT_HEALTHCHANGE);
		ASSERT_TRUE(events.registerLuaEvent(event));

		for (int hit = 0; hit < 3; ++hit) {
			auto damage = createDamage(-10, COMBAT_FIREDAMAGE);
			event->executeHealthChange(creature(), nullptr, damage);
			expectDamage(damage, wrong.primary, wrong.primaryType, 0, COMBAT_PHYSICALDAMAGE);
		}
		ASSERT_EQ(1U, logger().logCount());
		const auto [level, message] = logger().getLogEntry(0);
		EXPECT_EQ("warning", level);
		EXPECT_NE(std::string::npos, message.find("Event Test]")) << message;
		EXPECT_NE(std::string::npos, message.find("return 0, primaryType, 0, secondaryType")) << message;

		events.clear();
		loadScript(*event, wrong.code);
		auto damage = createDamage(-10, COMBAT_FIREDAMAGE);
		event->executeHealthChange(creature(), nullptr, damage);
		EXPECT_EQ(2U, logger().logCount());
	}
}

TEST_F(HealthChangeEventTest, AScriptThatFailsKeepsTheDamage) {
	CreatureEvent event;
	loadScript(event, "error('failed')");
	auto damage = createDamage(-10, COMBAT_FIREDAMAGE, -3, COMBAT_ICEDAMAGE);

	event.executeHealthChange(creature(), nullptr, damage);

	expectDamage(damage, -10, COMBAT_FIREDAMAGE, -3, COMBAT_ICEDAMAGE);
	EXPECT_EQ(0U, countLogs("warning"));
	EXPECT_LT(0U, countLogs("error"));
}

// The sign is what tells a gain of mana from a loss, so it stays.
TEST_F(HealthChangeEventTest, TheManaKeepsItsSign) {
	CreatureEvent event;
	loadScript(event, PASS_ON);
	auto damage = createDamage(-10, COMBAT_MANADRAIN);

	event.executeManaChange(creature(), nullptr, damage);

	EXPECT_EQ("-10 6 0 255;", takeSeen());
	expectDamage(damage, -10, COMBAT_MANADRAIN, 0, COMBAT_NONE);
}
