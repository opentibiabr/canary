/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "creatures/npcs/npc.hpp"
#include "creatures/npcs/npcs.hpp"
#include "game/game.hpp"

class NpcScriptsTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		m_npc = std::make_shared<Npc>(m_type);
	}

	/// Gives the NPC a function that writes the name of the event and the arguments, and then runs the body.
	void setFunction(NpcsEvent_t event, const std::string &name, const std::string &body = "return true") {
		pushFunction(fmt::format("write('{}', ...) {}", name, body));
		m_type->info.eventType = event;
		EXPECT_TRUE(m_type->loadCallback());
	}

	std::shared_ptr<NpcType> m_type = std::make_shared<NpcType>("Seller");
	std::shared_ptr<Npc> m_npc;
	std::shared_ptr<Player> m_player = createPlayer("Buyer");
};

using Texts = std::vector<std::string>;

TEST_F(NpcScriptsTest, EachEventCallsItsOwnFunctionWithItsArguments) {
	setFunction(NPCS_EVENT_THINK, "think");
	setFunction(NPCS_EVENT_APPEAR, "appear");
	setFunction(NPCS_EVENT_DISAPPEAR, "disappear");
	setFunction(NPCS_EVENT_SAY, "say");
	setFunction(NPCS_EVENT_PLAYER_CHECK_ITEM, "check");
	setFunction(NPCS_EVENT_PLAYER_CLOSE_CHANNEL, "close");
	const auto monster = createMonster("Rat");

	m_npc->onThink(1000);
	EXPECT_EQ(Texts { "think Npc:Seller 1000" }, takeTexts());
	m_npc->onCreatureAppear(monster, false);
	EXPECT_EQ(Texts { "appear Npc:Seller Monster:Rat" }, takeTexts());
	m_npc->onRemoveCreature(monster, false);
	EXPECT_EQ(Texts { "disappear Npc:Seller Monster:Rat" }, takeTexts());
	m_npc->onCreatureSay(m_player, TALKTYPE_SAY, "hi");
	EXPECT_EQ(Texts { fmt::format("say Npc:Seller Player:Buyer {} hi", static_cast<int>(TALKTYPE_SAY)) }, takeTexts());
	m_npc->onPlayerCheckItem(m_player, 3031, 2);
	EXPECT_EQ(Texts { "check Npc:Seller Player:Buyer 3031 2" }, takeTexts());
	m_npc->onPlayerCloseChannel(m_player);
	EXPECT_EQ(Texts { "close Npc:Seller Player:Buyer" }, takeTexts());
}

TEST_F(NpcScriptsTest, OnlyPlayersAreHeard) {
	setFunction(NPCS_EVENT_SAY, "say");
	m_npc->onCreatureSay(createMonster("Rat"), TALKTYPE_SAY, "hi");
	EXPECT_EQ(Texts {}, takeTexts());
}

TEST_F(NpcScriptsTest, TheServerGoesOnUnlessTheScriptAnswersTrue) {
	// An NPC only talks with a player that is in the game.
	m_player->setGUID(4281);
	m_player->setID();
	g_game().addPlayer(m_player);
	const auto endsTheConversation = [this] {
		m_npc->setPlayerInteraction(m_player->getID(), 1);
		EXPECT_TRUE(m_npc->isInteractingWithPlayer(m_player->getID()));
		m_npc->onPlayerCloseChannel(m_player);
		return !m_npc->isInteractingWithPlayer(m_player->getID());
	};
	EXPECT_TRUE(endsTheConversation()) << "without a function";

	setFunction(NPCS_EVENT_PLAYER_CLOSE_CHANNEL, "close", "return true");
	EXPECT_FALSE(endsTheConversation());
	for (const auto* body : { "return false", "return nil", "", "error('broken')" }) {
		setFunction(NPCS_EVENT_PLAYER_CLOSE_CHANNEL, "close", body);
		EXPECT_TRUE(endsTheConversation()) << body;
	}
	EXPECT_EQ(5, takeTexts().size());
	EXPECT_EQ(1, countLogs("error", "broken"));
	g_game().removePlayer(m_player);
}

TEST_F(NpcScriptsTest, TooManyNestedCallsAreReportedWithTheNameOfTheNpc) {
	setFunction(NPCS_EVENT_PLAYER_CHECK_ITEM, "check", "act()");
	setAction([this] {
		m_npc->onPlayerCheckItem(m_player, 3031, 0);
	});
	m_npc->onPlayerCheckItem(m_player, 3031, 0);
	EXPECT_EQ(16, takeTexts().size());
	EXPECT_EQ(1, countLogs("error", "Npc Seller, event 8. Call stack overflow. Too many lua script calls being nested."));
}

TEST_F(NpcScriptsTest, AValueThatIsNotAFunctionKeepsTheOneOfBefore) {
	setFunction(NPCS_EVENT_PLAYER_CHECK_ITEM, "check");
	lua_pushnumber(g_luaEnvironment().getLuaState(), 1);
	EXPECT_FALSE(m_type->loadCallback());
	lua_settop(g_luaEnvironment().getLuaState(), 0);

	m_npc->onPlayerCheckItem(m_player, 3031, 0);
	EXPECT_EQ(1, takeTexts().size());
}

TEST_F(NpcScriptsTest, AnUnknownEventIsIgnored) {
	setFunction(static_cast<NpcsEvent_t>(NPCS_EVENT_LAST + 1), "unknown");
	for (const auto &function : m_type->info.functions) {
		EXPECT_FALSE(function.isBound());
	}
}
