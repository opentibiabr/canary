/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "lua/creature/creatureevent.hpp"

class CreatureEventsScriptsTest : public ScriptEventsTest {
protected:
	/// Registers an event that writes its name and arguments and then runs the body.
	void registerEvent(const std::string &name, const std::string &word, const std::string &body = "return true") const {
		run(fmt::format("local event = CreatureEvent('{0}') event:type('{1}') event:onLogin(function(...) write('{0}', ...) {2} end) event:register()", name, word, body));
	}

	[[nodiscard]] static std::shared_ptr<CreatureEvent> getEvent(const std::string &name) {
		const auto event = g_creatureEvents().getEventByName(name);
		EXPECT_NE(nullptr, event) << name;
		return event ? event : std::make_shared<CreatureEvent>();
	}
};

TEST_F(CreatureEventsScriptsTest, TheTableAndTheMethodsHaveTheSameKinds) {
	for (const auto &kind : creatureEventKinds) {
		EXPECT_EQ("true", run(fmt::format("return tostring(CreatureEvent('Kind'):type('{}'))", kind.word)));
		EXPECT_EQ("function", run(fmt::format("return type(CreatureEvent.{})", kind.callbackName)));
		EXPECT_EQ(kind.type, getCreatureEventType(kind.word));
	}
	EXPECT_EQ(CREATURE_EVENT_PREPAREDEATH, getCreatureEventType("PrepareDeath"));
	for (const std::string word : { "", "none", "onlogin" }) {
		EXPECT_EQ("false", run(fmt::format("return tostring(CreatureEvent('Kind'):type('{}'))", word)));
	}
	EXPECT_EQ(1U, countLogs("error", "Invalid type for creature event: onlogin"));
}

TEST_F(CreatureEventsScriptsTest, EachKindReceivesItsArguments) {
	for (const auto &kind : creatureEventKinds) {
		registerEvent(std::string(kind.word), std::string(kind.word));
	}
	const auto player = createPlayer("Hero");
	const auto monster = createMonster("Rat");
	const auto name = "Monster:" + monster->getName();
	CombatDamage damage;
	damage.primary = { COMBAT_PHYSICALDAMAGE, -10 };
	damage.secondary = { COMBAT_FIREDAMAGE, -5 };
	damage.origin = ORIGIN_MELEE;
	const auto damageText = fmt::format("-10 {} -5 {} {}", static_cast<int>(COMBAT_PHYSICALDAMAGE), static_cast<int>(COMBAT_FIREDAMAGE), static_cast<int>(ORIGIN_MELEE));
	const auto sizesText = fmt::format("10 {} 5 {} {}", static_cast<int>(COMBAT_PHYSICALDAMAGE), static_cast<int>(COMBAT_FIREDAMAGE), static_cast<int>(ORIGIN_MELEE));

	EXPECT_TRUE(getEvent("login")->executeOnLogin(player));
	EXPECT_TRUE(getEvent("logout")->executeOnLogout(player));
	EXPECT_TRUE(getEvent("think")->executeOnThink(monster, 1000));
	EXPECT_TRUE(getEvent("preparedeath")->executeOnPrepareDeath(monster, nullptr, 30));
	EXPECT_TRUE(getEvent("death")->executeOnDeath(monster, nullptr, player, nullptr, true, false));
	getEvent("kill")->executeOnKill(player, monster, true);
	EXPECT_TRUE(getEvent("advance")->executeAdvance(player, SKILL_LEVEL, 8, 10));
	getEvent("modalwindow")->executeModalWindow(player, 1000, 1, 255);
	EXPECT_TRUE(getEvent("textedit")->executeTextEdit(player, nullptr, "a text"));
	auto health = damage;
	getEvent("healthchange")->executeHealthChange(monster, player, health);
	getEvent("manachange")->executeManaChange(monster, nullptr, damage);
	getEvent("extendedopcode")->executeExtendedOpcode(player, 200, "buffer");

	const std::vector<std::string> expected {
		"login Player:Hero",
		"logout Player:Hero",
		"think " + name + " 1000",
		"preparedeath " + name + " nil 30",
		"death " + name + " {0000} Player:Hero nil true false",
		"kill Player:Hero " + name + " true",
		"advance Player:Hero 14 8 10",
		"modalwindow Player:Hero 1000 1 255",
		"textedit Player:Hero {0000} a text",
		"healthchange " + name + " Player:Hero " + sizesText,
		"manachange " + name + " nil " + damageText,
		"extendedopcode Player:Hero 200 buffer",
	};
	EXPECT_EQ(expected, takeTexts());
	EXPECT_EQ(1U, countLogs("warning", "Deprecated use of onKill event."));
}

TEST_F(CreatureEventsScriptsTest, TheResultsOfAHealthChangeHaveTheSignOfThePrimaryType) {
	struct Case {
		std::string results;
		int32_t primary;
		int32_t secondary;
	};
	const auto monster = createMonster("Rat");
	const std::vector<Case> cases {
		{ "10, 0, 5, 7", -10, -5 },
		{ "-10, 0, 5, 1", -10, -5 },
		{ "-10, 7, -5, 0", 10, 5 },
		{ "'12.9', 1, true, 1", -12, 0 },
		{ "", 0, 0 },
	};
	for (size_t i = 0; i < cases.size(); ++i) {
		const auto name = fmt::format("Health{}", i);
		registerEvent(name, "healthchange", "return " + cases[i].results);
		CombatDamage damage;
		damage.primary = { COMBAT_FIREDAMAGE, -100 };
		damage.secondary = { COMBAT_FIREDAMAGE, -50 };
		damage.origin = ORIGIN_SPELL;
		getEvent(name)->executeHealthChange(monster, nullptr, damage);
		EXPECT_EQ(cases[i].primary, damage.primary.value) << cases[i].results;
		EXPECT_EQ(cases[i].secondary, damage.secondary.value) << cases[i].results;
		EXPECT_EQ(ORIGIN_SPELL, damage.origin);
	}
}

TEST_F(CreatureEventsScriptsTest, TheResultsOfAManaChangeStayAsTheyAre) {
	registerEvent("Mana", "manachange", "return 10, 1, -5, 7");
	registerEvent("Broken", "manachange", "error('broken')");
	const auto monster = createMonster("Rat");
	CombatDamage damage;
	damage.primary = { COMBAT_FIREDAMAGE, -100 };
	getEvent("Mana")->executeManaChange(monster, nullptr, damage);
	EXPECT_EQ(10, damage.primary.value);
	EXPECT_EQ(1, damage.primary.type);
	EXPECT_EQ(-5, damage.secondary.value);
	EXPECT_EQ(COMBAT_HEALING, damage.secondary.type);

	getEvent("Broken")->executeManaChange(monster, nullptr, damage);
	EXPECT_EQ(10, damage.primary.value);
	EXPECT_EQ(-5, damage.secondary.value);
}

TEST_F(CreatureEventsScriptsTest, TheLoginsRunByNameUntilOneRefuses) {
	registerEvent("b", "login", "return false");
	registerEvent("B", "login");
	registerEvent("c", "login");
	registerEvent("a", "logout");
	registerEvent("a2", "login");
	const auto player = createPlayer("Hero");

	EXPECT_FALSE(g_creatureEvents().playerLogin(player));
	EXPECT_EQ((std::vector<std::string> { "B Player:Hero", "a2 Player:Hero", "b Player:Hero" }), takeTexts());
	EXPECT_TRUE(g_creatureEvents().playerLogout(player));
	EXPECT_TRUE(g_creatureEvents().playerAdvance(player, SKILL_LEVEL, 1, 2));
	EXPECT_EQ((std::vector<std::string> { "a Player:Hero" }), takeTexts());
}

TEST_F(CreatureEventsScriptsTest, AnEventRegisteredDuringThePassRunsOnlyWhenItsNameComesLater) {
	registerEvent("b", "login", "act() return true");
	registerEvent("d", "login");
	setAction([this] {
		registerEvent("a", "login");
		registerEvent("c", "login");
	});
	EXPECT_TRUE(g_creatureEvents().playerLogin(createPlayer("Hero")));
	EXPECT_EQ((std::vector<std::string> { "b Player:Hero", "c Player:Hero", "d Player:Hero" }), takeTexts());
}

TEST_F(CreatureEventsScriptsTest, AScriptCanChangeTheKindOfARegisteredEvent) {
	run("event = CreatureEvent('b') event:type('login') event:onLogin(function() write('b') event:type('logout') return true end) event:register()");
	registerEvent("c", "login");
	const auto player = createPlayer("Hero");
	EXPECT_TRUE(g_creatureEvents().playerLogin(player));
	EXPECT_EQ((std::vector<std::string> { "b", "c Player:Hero" }), takeTexts());

	EXPECT_TRUE(g_creatureEvents().playerLogin(player));
	EXPECT_TRUE(g_creatureEvents().playerLogout(player));
	EXPECT_EQ((std::vector<std::string> { "c Player:Hero", "b" }), takeTexts());
}

TEST_F(CreatureEventsScriptsTest, OnlyANewNameIsRegistered) {
	const std::string code = "local event = CreatureEvent('Name') {} return tostring(event:register())";
	EXPECT_EQ("false", run(fmt::format(fmt::runtime(code), "event:type('login')")));
	EXPECT_EQ(0U, getLogger().logCount());
	EXPECT_EQ("false", run(fmt::format(fmt::runtime(code), "event:onLogin(function() end)")));
	EXPECT_EQ(1U, countLogs("error", "Trying to register event without type for script: "));

	EXPECT_EQ("true", run(fmt::format(fmt::runtime(code), "event:type('login') event:onLogin(function() write('first') return true end)")));
	EXPECT_EQ("false", run(fmt::format(fmt::runtime(code), "event:type('login') event:onLogin(function() write('second') return true end)")));
	EXPECT_TRUE(g_creatureEvents().playerLogin(createPlayer("Hero")));
	EXPECT_EQ((std::vector<std::string> { "first" }), takeTexts());
}

TEST_F(CreatureEventsScriptsTest, AReloadKeepsTheEventsThatTheCreaturesHave) {
	registerEvent("Same", "death", "write('old')");
	registerEvent("Gone", "death");
	registerEvent("Changed", "death");
	const auto monster = createMonster("Rat");
	for (const std::string name : { "Changed", "Gone", "Same" }) {
		EXPECT_TRUE(monster->registerCreatureEvent(name));
		EXPECT_FALSE(monster->registerCreatureEvent(name));
	}
	const auto event = getEvent("Same");
	const auto gone = getEvent("Gone");

	g_creatureEvents().clear();
	EXPECT_FALSE(event->isLoaded());
	registerEvent("Same", "death", "write('new') return true");
	registerEvent("Changed", "think");

	EXPECT_EQ(event, getEvent("Same"));
	EXPECT_TRUE(event->executeOnDeath(monster, nullptr, nullptr, nullptr, false, false));
	EXPECT_EQ("new", takeTexts().back());
	EXPECT_EQ(nullptr, g_creatureEvents().getEventByName("Gone"));
	EXPECT_EQ(nullptr, g_creatureEvents().getEventByName("Changed"));
	// The monster still has the event that came back, and an unloaded one cannot be asked for.
	EXPECT_FALSE(monster->registerCreatureEvent("Same"));
	EXPECT_FALSE(monster->unregisterCreatureEvent("Gone"));
	EXPECT_TRUE(monster->unregisterCreatureEvent("Same"));
	EXPECT_FALSE(monster->registerCreatureEvent("Unknown"));

	// The registry did not forget the one that was missing: the same object comes back.
	registerEvent("Gone", "death");
	EXPECT_EQ(gone, getEvent("Gone"));
}

TEST_F(CreatureEventsScriptsTest, AnotherObjectGivesNil) {
	for (const std::string method : { "type", "register", "onLogin", "onDeath" }) {
		EXPECT_EQ("nil", run(fmt::format("return tostring(CreatureEvent.{}(GlobalEvent('Other'), 'login'))", method))) << method;
	}
}
