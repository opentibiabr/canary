/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/effects/fear_effect.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

TEST(PlayerFearWalkTest, FearEndDropsTheFleeStepsLeft) {
	UPDATE_OTSYS_TIME();
	const auto tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	const auto player = std::make_shared<Player>();
	player->setGroup(std::make_shared<Group>());
	player->setParent(tile);

	const auto fear = Condition::create(CONDITION_FEARED, { .source = CONDITIONID_COMBAT, .duration = 6000 });
	ASSERT_TRUE(fear);
	fear->setCasterPosition(Position(100, 98, 7));
	ASSERT_TRUE(player->addCondition(fear));

	// The flee path's steps, as Game::forcePlayerAutoWalk queues them.
	player->startAutoWalk({ DIRECTION_SOUTH, DIRECTION_SOUTH, DIRECTION_SOUTH }, true);
	ASSERT_EQ(3, player->getWalkSize());

	player->removeCondition(CONDITION_FEARED);

	EXPECT_FALSE(player->hasCondition(CONDITION_FEARED));
	EXPECT_EQ(0, player->getWalkSize());
}

TEST(PlayerFearWalkTest, QueuedFleePathNeedsTheFear) {
	UPDATE_OTSYS_TIME();
	const auto tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	const auto player = std::make_shared<Player>();
	player->setName("Queued Flee Path");
	player->setGUID(910001);
	player->setID();
	player->setGroup(std::make_shared<Group>());
	player->setParent(tile);
	g_game().addPlayer(player);

	const std::vector<Direction> path { DIRECTION_SOUTH, DIRECTION_SOUTH, DIRECTION_SOUTH };
	ASSERT_TRUE(player->addCondition(Condition::create(CONDITION_FEARED, { .source = CONDITIONID_COMBAT, .duration = 6000 })));
	conditions::FearEffect::walk(player->getID(), path);
	EXPECT_EQ(3, player->getWalkSize());

	// The fear ends between the search of the path and the walk.
	player->removeCondition(CONDITION_FEARED);
	conditions::FearEffect::walk(player->getID(), path);
	EXPECT_EQ(0, player->getWalkSize());

	g_game().removePlayer(player);
}
