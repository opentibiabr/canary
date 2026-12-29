/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/monster_conditions.hpp"
#include "creatures/monsters/monsters.hpp"

#include <gtest/gtest.h>

TEST(MonsterConditionsTest, OtherSpellsGiveNoState) {
	EXPECT_FALSE(conditions::createMonsterState("melee", MonsterSpell()));
}

TEST(MonsterConditionsTest, StatesHaveADefaultDuration) {
	MonsterSpell spell;
	const auto fear = conditions::createMonsterState("fear", spell);
	ASSERT_TRUE(fear && fear->condition);
	EXPECT_EQ(CONDITION_FEARED, fear->condition->getType());
	EXPECT_EQ(6000, fear->condition->getDuration());
	EXPECT_TRUE(fear->aggressive);

	spell.duration = 3000;
	const auto invisible = conditions::createMonsterState("invisible", spell);
	ASSERT_TRUE(invisible && invisible->condition);
	EXPECT_EQ(CONDITION_INVISIBLE, invisible->condition->getType());
	EXPECT_EQ(3000, invisible->condition->getDuration());
	EXPECT_FALSE(invisible->aggressive);
}

TEST(MonsterConditionsTest, TheChangeOfSpeedChoosesTheType) {
	MonsterSpell spell;
	spell.speedChange = 300;
	const auto faster = conditions::createMonsterState("speed", spell);
	ASSERT_TRUE(faster && faster->condition);
	EXPECT_EQ(CONDITION_HASTE, faster->condition->getType());
	EXPECT_FALSE(faster->aggressive);

	spell.speedChange = -300;
	const auto slower = conditions::createMonsterState("speed", spell);
	ASSERT_TRUE(slower && slower->condition);
	EXPECT_EQ(CONDITION_PARALYZE, slower->condition->getType());
	EXPECT_TRUE(slower->aggressive);
}

TEST(MonsterConditionsTest, AnOutfitSpellNeedsALook) {
	MonsterSpell spell;
	const auto missing = conditions::createMonsterState("outfit", spell);
	ASSERT_TRUE(missing);
	EXPECT_FALSE(missing->condition);

	spell.outfitItem = 2916;
	const auto item = conditions::createMonsterState("outfit", spell);
	ASSERT_TRUE(item && item->condition);
	EXPECT_EQ(CONDITION_OUTFIT, item->condition->getType());
	EXPECT_FALSE(item->aggressive);
}

TEST(MonsterConditionsTest, DamageUsesTheMinimumWhenThereIsNoMaximum) {
	MonsterSpell spell;
	spell.conditionType = CONDITION_FIRE;
	spell.conditionMinDamage = -100;
	spell.conditionStartDamage = 10;
	const auto damage = conditions::createMonsterDamage(spell);
	ASSERT_TRUE(damage);
	EXPECT_EQ(CONDITION_FIRE, damage->getType());
	EXPECT_EQ(100, std::abs(damage->getTotalDamage()));

	spell.conditionType = CONDITION_HASTE;
	EXPECT_FALSE(conditions::createMonsterDamage(spell));
}
