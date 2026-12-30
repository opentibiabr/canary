/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/conditions/condition.hpp"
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
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>

	#include <gtest/gtest.h>
#endif

// A player in the world that lost the client. The time without a pong is changed by hand, so no test waits.
class PingTimeoutTest : public ::testing::Test {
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
		runLua(
			"logoutRuns = 0 allowLogout = true "
			"local event = CreatureEvent('pingTimeoutLogout') event:type('logout') "
			"event:onLogout(function(player) logoutRuns = logoutRuns + 1 return allowLogout end) event:register()"
		);

		// The removal needs the map sector of the tile. The player is not in it, so nothing is saved.
		const Position position(5000, 5000, 7);
		(void)g_game().map.getOrCreateTile(position);
		m_tile = std::make_shared<DynamicTile>(position);

		m_player = std::make_shared<Player>();
		m_player->lastPing = OTSYS_TIME();
		m_player->lastPong = m_player->lastPing;
		m_player->setName("Ping Timeout");
		m_player->setGUID(1);
		m_player->setID();
		m_player->setGroup(std::make_shared<Group>());
		ASSERT_TRUE(m_player->setVocation(1));
		m_player->setTown(std::make_shared<Town>(1));
		m_player->setParent(m_tile);
		g_game().addPlayer(m_player);
	}

	void TearDown() override {
		g_creatureEvents().clear();
		if (m_player && !m_player->isRemoved()) {
			g_game().removePlayer(m_player);
		}
		m_player.reset();
		if (m_lua) {
			lua_gc(m_lua, LUA_GCCOLLECT, 0);
		}
		Item::items.getItems().resize(m_originalItemCount);
		(void)g_configManager().setConfigFileLua(m_originalConfigFile);
		std::filesystem::current_path(m_originalWorkingDirectory);
	}

	void runLua(const std::string &code) const {
		ASSERT_EQ(luaL_dostring(m_lua, code.c_str()), 0) << lua_tostring(m_lua, -1);
	}

	[[nodiscard]] std::string logoutRuns() const {
		lua_getglobal(m_lua, "logoutRuns");
		return Lua::popString(m_lua);
	}

	// Moves the last pong and the next try to the past, as if this time passed.
	void passTime(int64_t milliseconds) const {
		m_player->lastPong -= milliseconds;
		m_player->m_nextTimeoutLogout -= milliseconds;
	}

	// The last client that asked for the player waits for this task.
	void setPendingConnectTask(uint32_t task) const {
		m_player->m_pendingConnectTask = task;
	}

	// The task of a client that is lost before it takes the player.
	void connectLostClient(uint32_t task) const {
		const auto client = std::make_shared<ProtocolGame>(nullptr);
		client->eventConnect = task;
		client->connect(m_player->getName(), CLIENTOS_WINDOWS, m_player->getAccountId());
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}

	[[nodiscard]] const std::shared_ptr<DynamicTile> &tile() const {
		return m_tile;
	}

private:
	std::shared_ptr<DynamicTile> m_tile;
	std::shared_ptr<Player> m_player;
	lua_State* m_lua = nullptr;
	std::filesystem::path m_originalWorkingDirectory;
	std::string m_originalConfigFile;
	size_t m_originalItemCount = 0;
};

TEST_F(PingTimeoutTest, APlayerInAFightLogsOutWhenTheFightEnds) {
	ASSERT_TRUE(player()->addCondition(Condition::create(CONDITION_INFIGHT, { .source = CONDITIONID_DEFAULT, .duration = 60000 })));
	passTime(60000);
	player()->sendPing();
	player()->sendPing();
	EXPECT_FALSE(player()->isRemoved());
	EXPECT_EQ("0", logoutRuns());

	player()->removeCondition(CONDITION_INFIGHT);
	player()->sendPing();
	EXPECT_TRUE(player()->isRemoved());
	EXPECT_EQ("1", logoutRuns());
}

TEST_F(PingTimeoutTest, AScriptThatRefusesIsAskedAgainAfterAPause) {
	runLua("allowLogout = false");
	passTime(60000);
	player()->sendPing();
	player()->sendPing();
	passTime(59999);
	player()->sendPing();
	EXPECT_EQ("1", logoutRuns());

	passTime(1);
	player()->sendPing();
	EXPECT_EQ("2", logoutRuns());
	EXPECT_FALSE(player()->isRemoved());

	runLua("allowLogout = true");
	passTime(60000);
	player()->sendPing();
	EXPECT_EQ("3", logoutRuns());
	EXPECT_TRUE(player()->isRemoved());
}

TEST_F(PingTimeoutTest, APlayerThatAnswersAgainStays) {
	tile()->setFlag(TILESTATE_NOLOGOUT);
	passTime(60000);
	player()->sendPing();

	player()->receivePing();
	tile()->resetFlag(TILESTATE_NOLOGOUT);
	player()->sendPing();
	EXPECT_FALSE(player()->isRemoved());
	EXPECT_EQ("0", logoutRuns());

	// A second loss of the connection counts from the last answer.
	passTime(59999);
	player()->sendPing();
	EXPECT_FALSE(player()->isRemoved());
	passTime(1);
	player()->sendPing();
	EXPECT_TRUE(player()->isRemoved());
}

TEST_F(PingTimeoutTest, AClientLostWhileItTakesThePlayerDoesNotHoldTheLogout) {
	setPendingConnectTask(1);
	passTime(60000);
	player()->sendPing();
	EXPECT_FALSE(player()->isRemoved());

	connectLostClient(1);
	player()->sendPing();
	EXPECT_TRUE(player()->isRemoved());
}

TEST_F(PingTimeoutTest, AClientLostWhileANewerOneWaitsKeepsThePlayer) {
	setPendingConnectTask(2);
	passTime(60000);
	connectLostClient(1);
	player()->sendPing();
	EXPECT_FALSE(player()->isRemoved());

	connectLostClient(2);
	player()->sendPing();
	EXPECT_TRUE(player()->isRemoved());
}

TEST_F(PingTimeoutTest, AnIdlePlayerRunsTheLogoutEventsOnce) {
	player()->setTestIdleTime(24 * 60 * 60 * 1000);
	passTime(60000);
	player()->onThink(1000);
	EXPECT_TRUE(player()->isRemoved());
	EXPECT_EQ("1", logoutRuns());
}
