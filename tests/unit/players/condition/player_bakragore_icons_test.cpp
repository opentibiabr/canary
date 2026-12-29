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
#include "enums/player_icons.hpp"
#include "utils/tools.hpp"

class PlayerBakragoreIconsTest : public ::testing::Test {
protected:
	void SetUp() override {
		UPDATE_OTSYS_TIME();
		m_player->setGroup(std::make_shared<Group>());
		for (const auto icon : { IconBakragore::Taint1, IconBakragore::Taint2, IconBakragore::Taint3 }) {
			// The same condition the /bakragoreicon talkaction adds.
			ASSERT_TRUE(m_player->addCondition(Condition::create(CONDITION_BAKRAGORE, { .source = CONDITIONID_DEFAULT, .duration = -1, .subId = enumToValue(icon), .persistent = true })));
			ASSERT_TRUE(hasIcon(icon));
		}
	}

	bool hasIcon(IconBakragore icon) const {
		return m_player->hasCondition(CONDITION_BAKRAGORE, enumToValue(icon));
	}

	Player &player() const {
		return *m_player;
	}

private:
	std::shared_ptr<Player> m_player = std::make_shared<Player>();
};

TEST_F(PlayerBakragoreIconsTest, RemovingOneIconKeepsTheOthers) {
	player().removeBakragoreIcon(IconBakragore::Taint2);

	EXPECT_TRUE(hasIcon(IconBakragore::Taint1));
	EXPECT_FALSE(hasIcon(IconBakragore::Taint2));
	EXPECT_TRUE(hasIcon(IconBakragore::Taint3));
}

TEST_F(PlayerBakragoreIconsTest, RemovingAnIconThePlayerDoesNotHaveChangesNothing) {
	player().removeBakragoreIcon(IconBakragore::Taint4);

	EXPECT_EQ(3U, player().getConditionsByType(CONDITION_BAKRAGORE).size());
}

TEST_F(PlayerBakragoreIconsTest, RemovingAllIconsLeavesNone) {
	player().removeBakragoreIcons();

	EXPECT_TRUE(player().getConditionsByType(CONDITION_BAKRAGORE).empty());
}
