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
	#include <array>
	#include <cstdint>
#endif

#include "items/weapons/weapon_formulas.hpp"

using WeaponFormulas::AttackerPower;
using WeaponFormulas::ShotTarget;

namespace {
	// Level 100 gives 20 of damage alone.
	constexpr AttackerPower strong { .level = 100, .skill = 100, .attackFactor = 1.0f };

	void expectLimits(int32_t least, int32_t most, const WeaponFormulas::DamageLimits &limits) {
		EXPECT_EQ(least, limits.least);
		EXPECT_EQ(most, limits.most);
	}

	/// The chance of the distances from 1 to 7.
	void expectHitChances(uint32_t skill, int32_t maxHitChance, const std::array<int32_t, 7> &expected) {
		for (uint32_t distance = 1; distance <= expected.size(); ++distance) {
			EXPECT_EQ(expected[distance - 1], WeaponFormulas::getHitChance(skill, distance, maxHitChance)) << "skill " << skill << ", distance " << distance << ", limit " << maxHitChance;
		}
	}
}

// All the numbers here were calculated by hand.

TEST(WeaponFormulasTest, TheHitChanceStopsGrowingWithTheSkill) {
	expectHitChances(200, 75, { 75, 75, 75, 75, 75, 75, 74 });
	expectHitChances(200, 90, { 89, 89, 90, 89, 89, 90, 90 });
	expectHitChances(200, 100, { 99, 100, 100, 99, 99, 100, 100 });
}

TEST(WeaponFormulasTest, TheHitChanceOfALowSkill) {
	expectHitChances(10, 75, { 11, 32, 21, 15, 11, 11, 9 });
	expectHitChances(10, 90, { 13, 32, 20, 15, 13, 10, 10 });
	expectHitChances(10, 100, { 14, 36, 22, 17, 14, 8, 12 });
	EXPECT_EQ(-4, WeaponFormulas::getHitChance(0, 6, 100));
}

TEST(WeaponFormulasTest, OtherLimitsAreTheChanceItself) {
	expectHitChances(10, 91, { 91, 91, 91, 91, 91, 91, 91 });
	EXPECT_EQ(91, WeaponFormulas::getHitChance(10, 8, 91));
	EXPECT_EQ(0, WeaponFormulas::getHitChance(10, 3, 0));
}

TEST(WeaponFormulasTest, OtherDistancesHaveNoChance) {
	for (const int32_t maxHitChance : { 75, 90, 100 }) {
		EXPECT_EQ(0, WeaponFormulas::getHitChance(200, 0, maxHitChance));
		EXPECT_EQ(0, WeaponFormulas::getHitChance(200, 8, maxHitChance));
	}
}

TEST(WeaponFormulasTest, TheDamageOfAMonster) {
	// 50 * (40 * 0.05) + 40 * 0.5
	EXPECT_EQ(120, WeaponFormulas::getMaxMonsterMeleeDamage(50, 40));
	// 7 * (3 * 0.05) + 3 * 0.5 = 2.55, and it goes up.
	EXPECT_EQ(3, WeaponFormulas::getMaxMonsterMeleeDamage(7, 3));
	EXPECT_EQ(0, WeaponFormulas::getMaxMonsterMeleeDamage(0, 0));
}

TEST(WeaponFormulasTest, TheMeleeDamage) {
	// 0.085 * 50 * 100 + 20
	EXPECT_EQ(445, WeaponFormulas::getMaxMeleeDamage(strong, 50));
	// 0.085 * 0.5 * 50 * 100 + 20 = 232.5
	EXPECT_EQ(233, WeaponFormulas::getMaxMeleeDamage({ .level = 100, .skill = 100, .attackFactor = 0.5f }, 50));
	EXPECT_EQ(0, WeaponFormulas::getMaxMeleeDamage(strong, 0));
	EXPECT_EQ(0, WeaponFormulas::getMaxMeleeDamage(strong, -5));
}

TEST(WeaponFormulasTest, TheLimitsOfTheMeleeDamage) {
	expectLimits(20, 445, WeaponFormulas::getMeleeLimits(strong, 40, 10, 0.0, 1.0f));
	// The bonus counts only as whole points together with the rest: 50.9 is 50.
	expectLimits(20, 445, WeaponFormulas::getMeleeLimits(strong, 40, 10, 0.9, 1.0f));
	expectLimits(20, 667, WeaponFormulas::getMeleeLimits(strong, 40, 10, 0.0, 1.5f));
	// Without attack in the item only the element counts, and the damage can be zero.
	expectLimits(0, 105, WeaponFormulas::getMeleeLimits(strong, -3, 10, 0.0, 1.0f));
	expectLimits(20, 105, WeaponFormulas::getMeleeElementLimits(strong, 10, 1.0f));
}

TEST(WeaponFormulasTest, TheLimitsOfTheDistanceDamage) {
	// 0.09 * 100 * 50 + 20
	EXPECT_EQ(470, WeaponFormulas::getMaxDistanceDamage(strong, 50));
	// Without attack the level still counts, and in the melee formula it does not.
	EXPECT_EQ(20, WeaponFormulas::getMaxDistanceDamage(strong, 0));

	expectLimits(20, 470, WeaponFormulas::getDistanceLimits(strong, 50, false, ShotTarget::Other, 1.0f));
	expectLimits(20, 470, WeaponFormulas::getDistanceLimits(strong, 50, false, ShotTarget::Nobody, 1.0f));
	expectLimits(10, 470, WeaponFormulas::getDistanceLimits(strong, 50, false, ShotTarget::Player, 1.0f));
	expectLimits(10, 235, WeaponFormulas::getDistanceLimits(strong, 50, true, ShotTarget::Other, 1.0f));
	expectLimits(10, 235, WeaponFormulas::getDistanceLimits(strong, 50, true, ShotTarget::Nobody, 1.0f));
	expectLimits(5, 470, WeaponFormulas::getDistanceLimits(strong, 50, true, ShotTarget::Player, 1.0f));
	expectLimits(20, 470, WeaponFormulas::getDistanceLimits(strong, 50, false, ShotTarget::Other, 1.9f));
	expectLimits(20, 0, WeaponFormulas::getDistanceLimits(strong, 50, false, ShotTarget::Other, 0.9f));
}

TEST(WeaponFormulasTest, TheLimitsOfTheElementOfAShot) {
	expectLimits(20, 235, WeaponFormulas::getDistanceElementLimits(strong, 50, ShotTarget::Nobody, 1.0f));
	expectLimits(10, 235, WeaponFormulas::getDistanceElementLimits(strong, 50, ShotTarget::Other, 1.0f));
	expectLimits(5, 235, WeaponFormulas::getDistanceElementLimits(strong, 50, ShotTarget::Player, 1.0f));
	expectLimits(10, 352, WeaponFormulas::getDistanceElementLimits(strong, 50, ShotTarget::Other, 1.5f));
}

TEST(WeaponFormulasTest, TheElementTakesItsShareOfTheDamage) {
	const auto split = [](int32_t total, int32_t attack, int32_t element) {
		const auto shares = WeaponFormulas::splitDamage(total, attack, element);
		return std::array { shares.physical, shares.element };
	};
	EXPECT_EQ((std::array { -100, 0 }), split(-100, 40, 0));
	EXPECT_EQ((std::array { -75, -25 }), split(-100, 30, 10));
	// Each part loses its own decimals.
	EXPECT_EQ((std::array { -33, -66 }), split(-100, 10, 20));
	EXPECT_EQ((std::array { 0, -100 }), split(-100, 0, 20));
	// 110 * 32 / 55 is 64, but the share is rounded before it multiplies.
	EXPECT_EQ((std::array { -46, -63 }), split(-110, 23, 32));
}
