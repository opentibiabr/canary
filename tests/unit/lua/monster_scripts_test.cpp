/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

class MonsterScriptsTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		m_type->info.targetDistance = 4;
		m_monster = std::make_shared<Monster>(m_type);
	}

	/// Gives the monster a function that writes the name of the event and the arguments, and then runs the body.
	void setFunction(MonstersEvent_t event, const std::string &name, const std::string &body = "return true") {
		pushFunction(fmt::format("write('{}', ...) {}", name, body));
		m_type->info.eventType = event;
		EXPECT_TRUE(m_type->loadCallback());
	}

	/// The server ends a short challenge after onThink, and the icon of the challenge goes away with it.
	[[nodiscard]] bool thinkingEndsTheChallenge() {
		EXPECT_TRUE(m_monster->changeTargetDistance(1, 500));
		EXPECT_FALSE(m_monster->getIcons().empty());
		m_monster->onThink(1000);
		return m_monster->getIcons().empty();
	}

	std::shared_ptr<MonsterType> m_type = std::make_shared<MonsterType>("Archer");
	std::shared_ptr<Monster> m_monster;
	std::shared_ptr<Player> m_player = createPlayer("Hero");
};

using Texts = std::vector<std::string>;

TEST_F(MonsterScriptsTest, EachEventCallsItsOwnFunctionWithItsArguments) {
	setFunction(MONSTERS_EVENT_THINK, "think");
	setFunction(MONSTERS_EVENT_APPEAR, "appear");
	setFunction(MONSTERS_EVENT_DISAPPEAR, "disappear");
	setFunction(MONSTERS_EVENT_MOVE, "move", "local _, _, from, to = ... write(from.x, from.y, from.z, to.x, to.y, to.z) return true");
	setFunction(MONSTERS_EVENT_SAY, "say");
	setFunction(MONSTERS_EVENT_ATTACKED_BY_PLAYER, "attacked");
	setFunction(MONSTERS_EVENT_ON_SPAWN, "spawn", "local _, place = ... write(place.x, place.y, place.z)");
	const auto rat = createMonster("Rat");

	m_monster->onThink(1000);
	EXPECT_EQ(Texts { "think Monster:Archer 1000" }, takeTexts());
	m_monster->onCreatureAppear(rat, false);
	EXPECT_EQ(Texts { "appear Monster:Archer Monster:Rat" }, takeTexts());
	m_monster->onRemoveCreature(m_player, false);
	EXPECT_EQ(Texts { "disappear Monster:Archer Player:Hero" }, takeTexts());
	m_monster->onCreatureSay(m_player, TALKTYPE_SAY, "hi");
	EXPECT_EQ(Texts { fmt::format("say Monster:Archer Player:Hero {} hi", static_cast<int>(TALKTYPE_SAY)) }, takeTexts());
	m_monster->onAttackedByPlayer(m_player);
	EXPECT_EQ(Texts { "attacked Monster:Archer Player:Hero" }, takeTexts());

	m_monster->onCreatureMove(rat, nullptr, Position(5, 6, 7), nullptr, Position(1, 2, 3), false);
	const auto move = takeTexts();
	ASSERT_EQ(2, move.size());
	EXPECT_TRUE(move[0].starts_with("move Monster:Archer Monster:Rat"));
	EXPECT_EQ("1 2 3 5 6 7", move[1]);

	m_monster->onSpawn(Position(7, 8, 9));
	const auto spawn = takeTexts();
	ASSERT_EQ(2, spawn.size());
	EXPECT_TRUE(spawn[0].starts_with("spawn Monster:Archer"));
	EXPECT_EQ("7 8 9", spawn[1]);
}

TEST_F(MonsterScriptsTest, TheServerGoesOnUnlessTheScriptAnswersTrue) {
	EXPECT_TRUE(thinkingEndsTheChallenge()) << "without a function";

	setFunction(MONSTERS_EVENT_THINK, "think", "return true");
	EXPECT_FALSE(thinkingEndsTheChallenge());
	for (const auto* body : { "return false", "return nil", "", "error('broken')" }) {
		setFunction(MONSTERS_EVENT_THINK, "think", body);
		EXPECT_TRUE(thinkingEndsTheChallenge()) << body;
	}
	EXPECT_EQ(5, takeTexts().size());
	EXPECT_EQ(1, countLogs("error", "broken"));
}

TEST_F(MonsterScriptsTest, TooManyNestedCallsAreReportedAndTheServerDoesNotGoOn) {
	// The functions that run answer true, so only the call that could not be made can end the challenge.
	setFunction(MONSTERS_EVENT_THINK, "think", "act() return true");
	setAction([this] {
		m_monster->onThink(1000);
	});
	EXPECT_FALSE(thinkingEndsTheChallenge());
	EXPECT_EQ(16, takeTexts().size());
	EXPECT_EQ(1, countLogs("error", "Monster Archer, event 1. Call stack overflow. Too many lua script calls being nested."));
}

TEST_F(MonsterScriptsTest, WhatIsRefusedKeepsTheFunctionOfBefore) {
	setFunction(MONSTERS_EVENT_SAY, "say");
	lua_pushnumber(g_luaEnvironment().getLuaState(), 1);
	EXPECT_FALSE(m_type->loadCallback());
	lua_settop(g_luaEnvironment().getLuaState(), 0);

	for (const auto event : { MONSTERS_EVENT_NONE, static_cast<MonstersEvent_t>(MONSTERS_EVENT_ON_SPAWN + 1), static_cast<MonstersEvent_t>(255) }) {
		pushFunction("write('unknown')");
		m_type->info.eventType = event;
		EXPECT_FALSE(m_type->loadCallback());
	}
	EXPECT_EQ(3, countLogs("error", "[MonsterType::loadCallback] - Unknown event type"));

	m_monster->onCreatureSay(m_player, TALKTYPE_SAY, "hi");
	EXPECT_EQ(1, takeTexts().size());
	EXPECT_EQ(1, std::ranges::count_if(m_type->info.functions, &ScriptFunction::isBound));
}
