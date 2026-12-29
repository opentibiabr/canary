/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/condition.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

TEST(PlayerLightTest, LightWithLevelZeroDoesNotStopTheServer) {
	UPDATE_OTSYS_TIME();
	const auto tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	const auto player = std::make_shared<Player>();
	player->setGroup(std::make_shared<Group>());
	player->setParent(tile);

	const auto light = Condition::createCondition(CONDITIONID_COMBAT, CONDITION_LIGHT, 5000, 0);
	ASSERT_TRUE(light);
	EXPECT_TRUE(player->addCondition(light));
	EXPECT_TRUE(player->hasCondition(CONDITION_LIGHT));
}
