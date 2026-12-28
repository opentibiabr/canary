/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
#endif

#include "creatures/monsters/spawns/spawn_monster.hpp"
#include "creatures/npcs/spawns/spawn_npc.hpp"
#include "game/game.hpp"
#include "lib/logging/in_memory_logger.hpp"
#include "lib/thread/thread_pool.hpp"
#include "lua/test_lua_environment.hpp"

// Spawn destructors cancel their pending check event through g_dispatcher().
// Game::shutdown is the last point where the dispatcher is guaranteed to be
// alive: after it, the process exits and static teardown may destroy the
// Dispatcher singleton before Game, whose Map still owns every spawn list that
// shutdown did not clear. A spawn with a pending check then calls stopEvent on
// a freed Dispatcher (heap-use-after-free, seen as "double free or corruption"
// on exit). Custom maps (data/world/custom, loaded by default with
// toggleMapCustom = true) keep their spawns in separate lists, so shutdown has
// to release those too.
namespace {
	class GameShutdownSpawnsTest : public ::testing::Test {
	protected:
		void SetUp() override {
			previousTestContainer = DI::getTestContainer();
			injector = std::make_unique<di::extension::injector<>>();
			InMemoryLogger::install(*injector);
			// Game::shutdown collects Lua garbage: give it a Lua state of its own.
			TestLuaEnvironment::install(*injector);
			DI::setTestContainer(injector.get());
			g_luaEnvironment().getLuaState();
		}

		void TearDown() override {
			// Game::shutdown created a Webhook, whose constructor posts a task that
			// uses it. The container may destroy the Webhook before the ThreadPool,
			// so let that task finish first.
			g_threadPool().wait_for_tasks();
			DI::setTestContainer(previousTestContainer);
			injector.reset();
		}

	private:
		di::extension::injector<>* previousTestContainer = nullptr;
		std::unique_ptr<di::extension::injector<>> injector;
	};

	constexpr int kCustomMapIndex = 3;
	const Position kSpawnPosition(100, 100, 7);
}

TEST_F(GameShutdownSpawnsTest, ReleasesEverySpawnListWithPendingChecks) {
	auto &map = g_game().map;

	auto customNpcSpawn = map.spawnsNpcCustomMaps[kCustomMapIndex].getSpawnNpcList().emplace_back(std::make_shared<SpawnNpc>(kSpawnPosition, 1));
	auto customMonsterSpawn = map.spawnsMonsterCustomMaps[kCustomMapIndex].getspawnMonsterList().emplace_back(std::make_shared<SpawnMonster>(kSpawnPosition, 1));
	auto mainNpcSpawn = map.spawnsNpc.getSpawnNpcList().emplace_back(std::make_shared<SpawnNpc>(kSpawnPosition, 1));
	auto mainMonsterSpawn = map.spawnsMonster.getspawnMonsterList().emplace_back(std::make_shared<SpawnMonster>(kSpawnPosition, 1));

	// The same calls a creature leaving an NPC's view or a spawned monster
	// dying make: each spawn now has a check scheduled on the dispatcher.
	customNpcSpawn->startSpawnNpcCheck();
	customMonsterSpawn->startSpawnMonsterCheck();
	mainNpcSpawn->startSpawnNpcCheck();
	mainMonsterSpawn->startSpawnMonsterCheck();

	const std::weak_ptr<SpawnNpc> weakCustomNpcSpawn = customNpcSpawn;
	const std::weak_ptr<SpawnMonster> weakCustomMonsterSpawn = customMonsterSpawn;
	const std::weak_ptr<SpawnNpc> weakMainNpcSpawn = mainNpcSpawn;
	const std::weak_ptr<SpawnMonster> weakMainMonsterSpawn = mainMonsterSpawn;
	customNpcSpawn.reset();
	customMonsterSpawn.reset();
	mainNpcSpawn.reset();
	mainMonsterSpawn.reset();

	g_game().shutdown();

	EXPECT_TRUE(map.spawnsNpcCustomMaps[kCustomMapIndex].getSpawnNpcList().empty());
	EXPECT_TRUE(map.spawnsMonsterCustomMaps[kCustomMapIndex].getspawnMonsterList().empty());
	EXPECT_TRUE(map.spawnsNpc.getSpawnNpcList().empty());
	EXPECT_TRUE(map.spawnsMonster.getspawnMonsterList().empty());
	// Destroyed here, while the dispatcher is alive, and not later in ~Map.
	EXPECT_TRUE(weakCustomNpcSpawn.expired());
	EXPECT_TRUE(weakCustomMonsterSpawn.expired());
	EXPECT_TRUE(weakMainNpcSpawn.expired());
	EXPECT_TRUE(weakMainMonsterSpawn.expired());
}
