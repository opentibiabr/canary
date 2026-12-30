/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/creatures_definitions.hpp"
#include "creatures/players/flat_damage_healing.hpp"

TEST(FlatDamageHealingTest, CalculatesEveryTierBoundaryWithoutGaps) {
	const std::array<std::pair<uint32_t, uint16_t>, 20> expectations = { {
		{ 0, 0 },
		{ 1, 0 },
		{ 4, 0 },
		{ 5, 1 },
		{ 499, 99 },
		{ 500, 100 },
		{ 501, 100 },
		{ 505, 100 },
		{ 506, 101 },
		{ 1099, 199 },
		{ 1100, 200 },
		{ 1101, 200 },
		{ 1799, 299 },
		{ 1800, 300 },
		{ 1801, 300 },
		{ 2599, 399 },
		{ 2600, 400 },
		{ 2601, 400 },
		{ 3499, 499 },
		{ 3500, 500 },
	} };

	for (const auto &[level, expected] : expectations) {
		EXPECT_EQ(FlatDamageHealing::calculateBase(level), expected) << "level=" << level;
	}
}

TEST(FlatDamageHealingTest, CombinesBaseAndWheelOnceWithProtocolSaturation) {
	auto stats = FlatDamageHealing::calculate(1100, 20);
	EXPECT_EQ(stats.base, 200);
	EXPECT_EQ(stats.wheel, 20);
	EXPECT_EQ(stats.total, 220);
	EXPECT_EQ(FlatDamageHealing::calculateBase(1100), stats.base);

	stats = FlatDamageHealing::calculate(std::numeric_limits<uint32_t>::max(), 20);
	EXPECT_EQ(stats.base, std::numeric_limits<uint16_t>::max());
	EXPECT_EQ(stats.total, std::numeric_limits<uint16_t>::max());

	stats = FlatDamageHealing::calculate(500, -1);
	EXPECT_EQ(stats.wheel, 0);
	EXPECT_EQ(stats.total, 100);

	stats = FlatDamageHealing::calculate(0, std::numeric_limits<int32_t>::max());
	EXPECT_EQ(stats.wheel, std::numeric_limits<uint16_t>::max());
	EXPECT_EQ(stats.total, std::numeric_limits<uint16_t>::max());
}

TEST(FlatDamageHealingTest, AugmentableShareLeavesOutTheLevelPart) {
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(1000, 0), 1.0);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(400, 100), 0.75);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(-400, 100), 0.75);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(100, 100), 0.0);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(-50, 100), 0.0);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShare(0, 0), 0.0);
}

TEST(FlatDamageHealingTest, OnlyBaseAugmentsLeaveOutTheLevelPart) {
	CombatDamage damage;
	damage.damageMultiplier = 35;
	damage.healingMultiplier = 12;
	damage.baseDamageAugment = 380;
	damage.baseHealingAugment = 125;
	EXPECT_FALSE(damage.isEmpty());

	EXPECT_DOUBLE_EQ(damage.getDamageBonusPercent(), 415.0);
	EXPECT_DOUBLE_EQ(damage.getHealingBonusPercent(), 137.0);

	damage.augmentableShare = FlatDamageHealing::augmentableShare(-400, 100);
	EXPECT_DOUBLE_EQ(damage.getDamageBonusPercent(), 320.0);
	EXPECT_DOUBLE_EQ(damage.getHealingBonusPercent(), 105.75);
}

TEST(FlatDamageHealingTest, BonusWithoutLevelPartIsFullyAugmented) {
	// Roll of 500 with 100 from the level, and then 10 from a skill: the augment raises 410 of the 510.
	const auto share = FlatDamageHealing::augmentableShare(-500, 100);
	EXPECT_NEAR(FlatDamageHealing::augmentableShareAfterBonus(share, -500, -510) * 510, 410.0, 1e-9);
	EXPECT_NEAR(FlatDamageHealing::augmentableShareAfterBonus(share, 500, 510) * 510, 410.0, 1e-9);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShareAfterBonus(share, -500, -500), share);
	EXPECT_DOUBLE_EQ(FlatDamageHealing::augmentableShareAfterBonus(1.0, 0, 0), 1.0);
}

TEST(FlatDamageHealingTest, AugmentKeepsTheLastPointOfAWholeBonus) {
	CombatDamage damage;
	damage.baseDamageAugment = 380;
	for (int32_t roll = 105; roll <= 5000; roll += 5) {
		// 380% of a multiple of 5 is a whole number.
		const int32_t expected = (roll - 100) / 5 * 19;
		damage.augmentableShare = FlatDamageHealing::augmentableShare(-roll, 100);
		EXPECT_EQ(FlatDamageHealing::wholePart(roll * damage.getDamageBonusPercent() / 100.), expected) << "roll=" << roll;
		EXPECT_EQ(FlatDamageHealing::wholePart(-roll * damage.getDamageBonusPercent() / 100.), -expected) << "roll=" << roll;
	}

	EXPECT_EQ(FlatDamageHealing::wholePart(3.55), 3);
	EXPECT_EQ(FlatDamageHealing::wholePart(-3.55), -3);
	EXPECT_EQ(FlatDamageHealing::wholePart(0.0), 0);
}
