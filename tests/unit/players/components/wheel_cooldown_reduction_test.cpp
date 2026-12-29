/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/combat/spells.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/players/components/wheel/player_wheel.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
#endif

class WheelCooldownReductionTest : public ::testing::Test {
protected:
	static constexpr uint16_t firstSpell = 60001;
	static constexpr uint16_t secondSpell = 60002;

	void SetUp() override {
		UPDATE_OTSYS_TIME();
		g_spells().clear();
		registerSpell(firstSpell, "wheel cooldown first", SPELLGROUP_CRIPPLING);
		registerSpell(secondSpell, "wheel cooldown second", SPELLGROUP_NONE);

		player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		player->setParent(tile);
	}

	void TearDown() override {
		g_spells().clear();
	}

	static void registerSpell(uint16_t id, const std::string &words, SpellGroup_t secondaryGroup) {
		const auto spell = std::make_shared<InstantSpell>();
		spell->setSpellId(id);
		spell->setName(words);
		spell->setWords(words);
		spell->setSecondaryGroup(secondaryGroup);
		g_spells().setInstantSpell(words, spell);
	}

	void addCooldown(ConditionType_t type, uint32_t subId, int32_t ticks) const {
		ASSERT_TRUE(player->addCondition(Condition::create(type, { .source = CONDITIONID_DEFAULT, .duration = ticks, .subId = subId })));
	}

	std::shared_ptr<DynamicTile> tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	std::shared_ptr<Player> player;
};

TEST_F(WheelCooldownReductionTest, CooldownsThatReachZeroAreRemoved) {
	addCooldown(CONDITION_SPELLCOOLDOWN, firstSpell, 3000);
	addCooldown(CONDITION_SPELLGROUPCOOLDOWN, SPELLGROUP_CRIPPLING, 2000);

	player->wheel().reduceAllSpellsCooldownTimer(3000);

	EXPECT_FALSE(player->hasCondition(CONDITION_SPELLCOOLDOWN, firstSpell));
	EXPECT_FALSE(player->hasCondition(CONDITION_SPELLGROUPCOOLDOWN, SPELLGROUP_CRIPPLING));
}

TEST_F(WheelCooldownReductionTest, SharedGroupIsReducedOnce) {
	constexpr uint16_t thirdSpell = 60003;
	registerSpell(thirdSpell, "wheel cooldown third", SPELLGROUP_CRIPPLING);
	addCooldown(CONDITION_SPELLCOOLDOWN, firstSpell, 6000);
	addCooldown(CONDITION_SPELLCOOLDOWN, thirdSpell, 6000);
	addCooldown(CONDITION_SPELLGROUPCOOLDOWN, SPELLGROUP_CRIPPLING, 5000);

	player->wheel().reduceAllSpellsCooldownTimer(3000);

	const auto group = player->getCondition(CONDITION_SPELLGROUPCOOLDOWN, CONDITIONID_DEFAULT, SPELLGROUP_CRIPPLING);
	ASSERT_TRUE(group);
	EXPECT_EQ(2000, group->getDuration());
}

TEST_F(WheelCooldownReductionTest, OtherCooldownsOnlyGetShorter) {
	addCooldown(CONDITION_SPELLCOOLDOWN, firstSpell, 1000);
	addCooldown(CONDITION_SPELLGROUPCOOLDOWN, SPELLGROUP_CRIPPLING, 8000);
	addCooldown(CONDITION_SPELLCOOLDOWN, secondSpell, 10000);

	player->wheel().reduceAllSpellsCooldownTimer(3000);

	EXPECT_FALSE(player->hasCondition(CONDITION_SPELLCOOLDOWN, firstSpell));
	const auto group = player->getCondition(CONDITION_SPELLGROUPCOOLDOWN, CONDITIONID_DEFAULT, SPELLGROUP_CRIPPLING);
	ASSERT_TRUE(group);
	EXPECT_EQ(5000, group->getDuration());
	const auto second = player->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_DEFAULT, secondSpell);
	ASSERT_TRUE(second);
	EXPECT_EQ(7000, second->getDuration());
}
