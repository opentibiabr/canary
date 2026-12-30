/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/vocation.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <limits>
	#include <tuple>
	#include <utility>
	#include <vector>
#endif

#include "config/configmanager.hpp"
#include "enums/player_wheel.hpp"
#include "../../../shared/imbuements/imbuements_test_fixture.hpp"

TEST(VocationSkillTriesTest, TheSameLevelAlwaysNeedsTheSameTries) {
	Vocation vocation(1);

	// 50 * 2^27 does not fit in 32 bits.
	constexpr uint64_t triesOfLevel38 = 6710886400;
	EXPECT_EQ(triesOfLevel38, vocation.getReqSkillTries(SKILL_CLUB, 38));
	EXPECT_EQ(triesOfLevel38, vocation.getReqSkillTries(SKILL_CLUB, 38));
}

TEST(VocationSkillTriesTest, TheTotalDoesNotDependOnEarlierQuestions) {
	Vocation asked(1);
	Vocation fresh(1);

	(void)asked.getReqSkillTries(SKILL_CLUB, 38);

	// 50 * (2^28 - 1), the sum of the levels 11 to 38.
	EXPECT_EQ(absl::uint128(13421772750), fresh.getTotalSkillTries(SKILL_CLUB, 38));
	EXPECT_EQ(absl::uint128(13421772750), asked.getTotalSkillTries(SKILL_CLUB, 38));
}

TEST(VocationSkillTriesTest, EachSkillHasItsOwnFirstCost) {
	const Vocation vocation(1);

	const std::array<uint64_t, 13> firstCosts { 50, 50, 50, 50, 30, 100, 20 };
	for (uint8_t skill = SKILL_FIRST; skill <= SKILL_LAST; ++skill) {
		EXPECT_EQ(firstCosts[skill], vocation.getReqSkillTries(skill, 11)) << static_cast<int>(skill);
		EXPECT_EQ(absl::uint128(firstCosts[skill]), vocation.getTotalSkillTries(skill, 11)) << static_cast<int>(skill);
	}
}

TEST(VocationSkillTriesTest, EachLevelNeedsMoreTries) {
	const Vocation vocation(1);

	const std::vector<std::tuple<uint16_t, uint64_t, uint64_t>> levels { { 10, 0, 0 }, { 11, 50, 50 }, { 12, 75, 125 }, { 13, 112, 237 } };
	for (const auto &[level, required, total] : levels) {
		EXPECT_EQ(required, vocation.getReqSkillTries(SKILL_FIST, level)) << level;
		EXPECT_EQ(absl::uint128(total), vocation.getTotalSkillTries(SKILL_FIST, level)) << level;
	}
	EXPECT_EQ(absl::uint128(5663), vocation.getTotalSkillTries(SKILL_FIST, 20));
	EXPECT_EQ(3355443200U, vocation.getReqSkillTries(SKILL_CLUB, 37));
	EXPECT_EQ(96600U, vocation.getReqSkillTries(SKILL_FISHING, 100));
}

TEST(VocationSkillTriesTest, TheLimitsNeedNoTries) {
	const Vocation vocation(1);

	for (const uint16_t level : { 0, 1, 10 }) {
		EXPECT_EQ(0U, vocation.getReqSkillTries(SKILL_FIST, level)) << level;
		EXPECT_EQ(absl::uint128(0), vocation.getTotalSkillTries(SKILL_FIST, level)) << level;
	}
	EXPECT_EQ(0U, vocation.getReqSkillTries(SKILL_LAST + 1, 20));
	EXPECT_EQ(absl::uint128(0), vocation.getTotalSkillTries(SKILL_LAST + 1, 20));
	EXPECT_EQ(0U, vocation.getReqSkillTries(255, 20));

	// The total of the last level is the one of the last level that can be reached.
	EXPECT_EQ(0U, vocation.getReqSkillTries(SKILL_FIST, 65535));
	EXPECT_EQ(vocation.getTotalSkillTries(SKILL_FIST, 1000), vocation.getTotalSkillTries(SKILL_FIST, 65535));
}

TEST(VocationManaTest, EachMagicLevelNeedsMoreMana) {
	const Vocation vocation(1);

	const std::vector<std::pair<uint32_t, uint64_t>> levels { { 0, 0 }, { 1, 1600 }, { 2, 6400 }, { 3, 25600 }, { 10, 419430400 }, { 11, 1677721600 } };
	for (const auto &[level, mana] : levels) {
		EXPECT_EQ(mana, vocation.getReqMana(level)) << level;
	}
	EXPECT_EQ(absl::uint128(0), vocation.getTotalMana(0));
	EXPECT_EQ(absl::uint128(33600), vocation.getTotalMana(3));

	constexpr auto lastLevel = std::numeric_limits<uint32_t>::max();
	EXPECT_EQ(0U, vocation.getReqMana(lastLevel));
	EXPECT_EQ(vocation.getTotalMana(1000), vocation.getTotalMana(lastLevel));
}

TEST(VocationManaTest, UsesTheMultiplierOfTheVocation) {
	VocationData data;
	data.manaMultiplier = 3.0f;
	const Vocation knight(1, data, {});
	EXPECT_EQ(4800U, knight.getReqMana(2));
	EXPECT_EQ(14400U, knight.getReqMana(3));
	EXPECT_EQ(absl::uint128(20800), knight.getTotalMana(3));

	data.manaMultiplier = 1.1f;
	const Vocation druid(2, data, {});
	const std::vector<std::pair<uint32_t, uint64_t>> levels { { 2, 1760 }, { 3, 1936 }, { 10, 3772 }, { 11, 4149 } };
	for (const auto &[level, mana] : levels) {
		EXPECT_EQ(mana, druid.getReqMana(level)) << level;
	}
}

TEST(VocationTest, HasTheDefaultsWithoutAFile) {
	const Vocation vocation(7);

	EXPECT_EQ(7U, vocation.getId());
	EXPECT_EQ("none", vocation.getVocName());
	EXPECT_EQ(500U, vocation.getCapGain());
	EXPECT_EQ(100U, vocation.getSoulMax());
	EXPECT_EQ(1500U, vocation.getBaseAttackSpeed());
	EXPECT_TRUE(vocation.canCombat());
	EXPECT_EQ(1.0f, vocation.getFactors().meleeDamage);
	EXPECT_TRUE(vocation.getSupremeGemModifiers().empty());
	EXPECT_EQ(0U, vocation.getWheelGemId(WheelGemQuality_t::Lesser));
}

class VocationReloadTest : public test::imbuements::ImbuementsTestBase { };

TEST_F(VocationReloadTest, AFailedReloadKeepsTheVocations) {
	const auto before = g_vocations().getVocation(1);
	ASSERT_NE(nullptr, before);

	(void)g_configManager().setConfigFileLua("tests/fixture/config/missing_core_test.lua");
	ASSERT_TRUE(g_configManager().reload());

	EXPECT_FALSE(g_vocations().reload());
	EXPECT_EQ(before, g_vocations().getVocation(1));
	EXPECT_EQ(1, g_vocations().getVocationId("test vocation"));
}

TEST_F(VocationReloadTest, AGoodReloadReplacesTheVocations) {
	const auto before = g_vocations().getVocation(1);

	ASSERT_TRUE(g_vocations().reload());

	EXPECT_NE(before, g_vocations().getVocation(1));
	EXPECT_EQ(1U, g_vocations().getVocations().size());
}

TEST_F(VocationReloadTest, TheRatesChangeTheRegenerationAndTheAttackSpeed) {
	VocationData data;
	data.regeneration.healthTicks = 12000;
	data.regeneration.healthAmount = 3;
	data.regeneration.manaTicks = 3000;
	data.regeneration.manaAmount = 2;
	data.attackSpeed = 2000;
	const Vocation vocation(1, data, {});

	EXPECT_EQ(12000U, vocation.getHealthGainTicks());
	EXPECT_EQ(3U, vocation.getHealthGainAmount());
	EXPECT_EQ(3000U, vocation.getManaGainTicks());
	EXPECT_EQ(2U, vocation.getManaGainAmount());
	EXPECT_EQ(120000U, vocation.getSoulGainTicks());
	EXPECT_EQ(2000U, vocation.getAttackSpeed());

	(void)g_configManager().setConfigFileLua("tests/fixture/config/vocation_rates_test.lua");
	ASSERT_TRUE(g_configManager().reload());

	EXPECT_EQ(3000U, vocation.getHealthGainTicks());
	EXPECT_EQ(7U, vocation.getHealthGainAmount());
	// Negative, too large and infinite.
	EXPECT_EQ(0U, vocation.getManaGainTicks());
	EXPECT_EQ(0U, vocation.getManaGainAmount());
	EXPECT_EQ(0U, vocation.getSoulGainTicks());
	EXPECT_EQ(0U, vocation.getAttackSpeed());
	EXPECT_EQ(2000U, vocation.getBaseAttackSpeed());
}
