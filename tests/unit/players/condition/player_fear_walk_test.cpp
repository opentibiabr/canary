/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

TEST(PlayerFearWalkTest, FearEndDropsTheFleeStepsLeft) {
	UPDATE_OTSYS_TIME();
	const auto tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	const auto player = std::make_shared<Player>();
	player->setGroup(std::make_shared<Group>());
	player->setParent(tile);

	const auto fear = Condition::createCondition(CONDITIONID_COMBAT, CONDITION_FEARED, 6000, 0);
	ASSERT_TRUE(fear);
	fear->setPositionParam(CONDITION_PARAM_CASTER_POSITION, Position(100, 98, 7));
	ASSERT_TRUE(player->addCondition(fear));

	// The flee path's steps, as Game::forcePlayerAutoWalk queues them.
	player->startAutoWalk({ DIRECTION_SOUTH, DIRECTION_SOUTH, DIRECTION_SOUTH }, true);
	ASSERT_EQ(3, player->getWalkSize());

	player->removeCondition(CONDITION_FEARED);

	EXPECT_FALSE(player->hasCondition(CONDITION_FEARED));
	EXPECT_EQ(0, player->getWalkSize());
}
