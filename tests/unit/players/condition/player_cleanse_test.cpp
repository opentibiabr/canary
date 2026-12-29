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

class PlayerCleanseTest : public ::testing::Test {
protected:
	void SetUp() override {
		UPDATE_OTSYS_TIME();
		player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		player->setParent(tile);
	}

	static std::shared_ptr<Condition> create(ConditionType_t type) {
		return Condition::createCondition(CONDITIONID_COMBAT, type, 5000, 0);
	}

	std::shared_ptr<DynamicTile> tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	std::shared_ptr<Player> player;
};

TEST_F(PlayerCleanseTest, RemovesEveryLevelOfHexAndProtectsFromAll) {
	ASSERT_TRUE(player->addCondition(create(CONDITION_LESSERHEX)));
	ASSERT_TRUE(player->addCondition(create(CONDITION_INTENSEHEX)));
	ASSERT_TRUE(player->addCondition(create(CONDITION_ROOTED)));
	EXPECT_EQ(2u, player->getCleansableConditions().size());

	player->cleanseCondition(CONDITION_LESSERHEX);
	const auto left = player->getCleansableConditions();
	ASSERT_EQ(1u, left.size());
	EXPECT_EQ(CONDITION_ROOTED, left.front()->getType());
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_LESSERHEX));
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_INTENSEHEX));
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_GREATERHEX));
	EXPECT_FALSE(player->isImmuneCleanse(CONDITION_ROOTED));
}

TEST_F(PlayerCleanseTest, IgnoresSuppressedConditions) {
	ASSERT_TRUE(player->addCondition(create(CONDITION_ROOTED)));
	std::array<ConditionType_t, ConditionType_t::CONDITION_COUNT> suppressed {};
	suppressed[CONDITION_ROOTED] = CONDITION_ROOTED;
	player->addConditionSuppressions(suppressed);
	EXPECT_TRUE(player->getCleansableConditions().empty());

	player->removeConditionSuppressions({ CONDITION_ROOTED });
	EXPECT_EQ(1u, player->getCleansableConditions().size());
}
