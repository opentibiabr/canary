/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/creature/creatureevent.hpp"
#include "lua/functions/events/creature_event_functions.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/luascript.hpp"
#include "lua/scripts/scripts.hpp"
#include "map/town.hpp"
#include "server/network/protocol/protocolgame.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>

	#include <gtest/gtest.h>
#endif

// Runs real creature events on players that are not connected to a client.
class PlayerEventsTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_originalWorkingDirectory = std::filesystem::current_path();
		m_originalConfigFile = g_configManager().getConfigFileLua();
		std::filesystem::current_path(TESTS_SOURCE_DIR);
		(void)g_configManager().setConfigFileLua("config.lua.dist");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_TRUE(g_vocations().reload());
		UPDATE_OTSYS_TIME();

		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}

		auto &scripts = g_scripts().getScriptInterface();
		ASSERT_TRUE(scripts.initState());
		m_lua = scripts.getLuaState();
		luaL_openlibs(m_lua);
		CreatureEventFunctions::init(m_lua);
		Lua::registerClass(m_lua, "Player", "");
		Lua::registerMetaMethod(m_lua, "Player", "__gc", Lua::luaSharedPtrGarbageCollection<Player>);

		m_tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	}

	void TearDown() override {
		g_creatureEvents().clear();
		g_game().setWorldType(m_originalWorldType);
		for (const auto &player : m_players) {
			g_game().removePlayer(player);
		}
		m_players.clear();
		lua_gc(m_lua, LUA_GCCOLLECT, 0);
		Item::items.getItems().resize(m_originalItemCount);
		(void)g_configManager().setConfigFileLua(m_originalConfigFile);
		std::filesystem::current_path(m_originalWorkingDirectory);
	}

	std::shared_ptr<Player> createPlayer(uint32_t guid, const std::shared_ptr<ProtocolGame> &protocol = nullptr) {
		const auto player = std::make_shared<Player>(protocol);
		player->setName(fmt::format("Events {}", guid));
		player->setGUID(guid);
		player->setID();
		player->setGroup(std::make_shared<Group>());
		EXPECT_TRUE(player->setVocation(1));
		player->setTown(std::make_shared<Town>(1));
		player->setParent(m_tile);
		g_game().addPlayer(player);
		m_players.push_back(player);
		return player;
	}

	// Registers an event as a script does.
	void registerEvent(const std::string &name, const std::string &type, const std::string &callback) const {
		runLua(fmt::format("local event = CreatureEvent('{}') event:type('{}') event:{} event:register()", name, type, callback));
		ASSERT_NE(nullptr, g_creatureEvents().getEventByName(name));
	}

	[[nodiscard]] std::string luaText(const std::string &name) const {
		lua_getglobal(m_lua, name.c_str());
		return Lua::popString(m_lua);
	}

	// Kills the victim and returns the unjustified flags of the death event, last hit first.
	std::string killVictim(const std::shared_ptr<Player> &victim) const {
		registerEvent("captureDeath", "death", "onDeath(function(creature, corpse, killer, mostDamageKiller, lastHit, mostDamage) deathFlags = tostring(lastHit) .. ' ' .. tostring(mostDamage) return true end)");
		EXPECT_TRUE(victim->registerCreatureEvent("captureDeath"));
		victim->setSkillLoss(false);
		victim->onDeath();
		return luaText("deathFlags");
	}

	void runLua(const std::string &code) const {
		ASSERT_EQ(luaL_dostring(m_lua, code.c_str()), 0) << lua_tostring(m_lua, -1);
	}

	[[nodiscard]] const std::shared_ptr<DynamicTile> &tile() const {
		return m_tile;
	}

private:
	std::shared_ptr<DynamicTile> m_tile;
	std::vector<std::shared_ptr<Player>> m_players;
	lua_State* m_lua = nullptr;
	WorldType_t m_originalWorldType = g_game().getWorldType();
	std::filesystem::path m_originalWorkingDirectory;
	std::string m_originalConfigFile;
	size_t m_originalItemCount = 0;
};

TEST_F(PlayerEventsTest, DeathTellsThatTheMostDamageKillWasUnjustified) {
	const auto victim = createPlayer(1);
	const auto lastHitter = createPlayer(2);
	const auto mostDamager = createPlayer(3);
	mostDamager->addAttacked(victim);
	victim->addDamagePoints(mostDamager, 100);
	victim->addDamagePoints(lastHitter, 10);

	EXPECT_EQ("false true", killVictim(victim));
	EXPECT_TRUE(mostDamager->hasKilled(victim));
	EXPECT_FALSE(lastHitter->hasKilled(victim));
}

TEST_F(PlayerEventsTest, DeathTellsBothFlagsWhenOnePlayerDidEverything) {
	const auto victim = createPlayer(1);
	const auto killer = createPlayer(2);
	killer->addAttacked(victim);
	victim->addDamagePoints(killer, 100);

	EXPECT_EQ("true true", killVictim(victim));
	EXPECT_TRUE(killer->hasKilled(victim));
}

TEST_F(PlayerEventsTest, AnUnjustifiedLastHitStillGivesTheOnlyFrag) {
	const auto victim = createPlayer(1);
	const auto lastHitter = createPlayer(2);
	const auto mostDamager = createPlayer(3);
	lastHitter->addAttacked(victim);
	mostDamager->addAttacked(victim);
	victim->addDamagePoints(mostDamager, 100);
	victim->addDamagePoints(lastHitter, 10);

	EXPECT_EQ("true false", killVictim(victim));
	EXPECT_TRUE(lastHitter->hasKilled(victim));
	EXPECT_FALSE(mostDamager->hasKilled(victim));
}

// There are no unjustified kills in such a world, so no flag may tell that there was one.
TEST_F(PlayerEventsTest, DeathHasNoUnjustifiedKillInAnEnforcedWorld) {
	g_game().setWorldType(WORLD_TYPE_PVP_ENFORCED);
	const auto victim = createPlayer(1);
	const auto lastHitter = createPlayer(2);
	const auto mostDamager = createPlayer(3);
	lastHitter->addAttacked(victim);
	mostDamager->addAttacked(victim);
	victim->addDamagePoints(mostDamager, 100);
	victim->addDamagePoints(lastHitter, 10);

	EXPECT_EQ("false false", killVictim(victim));
	EXPECT_FALSE(lastHitter->hasKilled(victim));
	EXPECT_FALSE(mostDamager->hasKilled(victim));
}

// Game.getOfflinePlayer gives such a player, and its character can be online at the same time.
TEST_F(PlayerEventsTest, RemovingAPlayerThatWasNeverPlacedDoesNotRunTheLogoutEvents) {
	const auto offline = std::make_shared<Player>();
	offline->setGroup(std::make_shared<Group>());
	runLua("logoutRuns = 0");
	registerEvent("countLogout", "logout", "onLogout(function(player) logoutRuns = logoutRuns + 1 return true end)");

	offline->removePlayer(true);

	EXPECT_EQ("0", luaText("logoutRuns"));
	EXPECT_FALSE(offline->isRemoved());
}

class PlayerRemovalTest : public PlayerEventsTest {
protected:
	void SetUp() override {
		PlayerEventsTest::SetUp();
		m_protocol = std::make_shared<ProtocolGame>(nullptr);
		m_player = createPlayer(1, m_protocol);
		m_protocol->player = m_player;
		// The script refuses, so the player stays and only the number of runs is checked.
		runLua("logoutRuns = 0");
		registerEvent("countLogout", "logout", "onLogout(function(player) logoutRuns = logoutRuns + 1 return false end)");
	}

	void TearDown() override {
		m_protocol->player.reset();
		m_player.reset();
		PlayerEventsTest::TearDown();
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}

private:
	std::shared_ptr<ProtocolGame> m_protocol;
	std::shared_ptr<Player> m_player;
};

TEST_F(PlayerRemovalTest, ARemovalThatCanBeRefusedRunsTheLogoutEventsOnce) {
	player()->removePlayer(true, false);

	EXPECT_EQ("1", luaText("logoutRuns"));
	EXPECT_FALSE(player()->isRemoved());
}

TEST_F(PlayerRemovalTest, ARemovalRefusedByTheTileDoesNotRunTheLogoutEvents) {
	tile()->setFlag(TILESTATE_NOLOGOUT);

	player()->removePlayer(true, false);

	EXPECT_EQ("0", luaText("logoutRuns"));
	EXPECT_FALSE(player()->isRemoved());
}
