/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/spell_formulas.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
#endif

namespace {
	constexpr auto maxInt = std::numeric_limits<int32_t>::max();
	constexpr auto maxUnsigned = std::numeric_limits<uint32_t>::max();
}

TEST(SpellFormulasTest, ManaCostPrefersTheFixedValueAndLimitsThePercent) {
	EXPECT_EQ(20U, SpellFormulas::baseManaCost(20, 50, 1000));
	EXPECT_EQ(33U, SpellFormulas::baseManaCost(0, 10, 339));
	EXPECT_EQ(maxUnsigned, SpellFormulas::baseManaCost(0, maxUnsigned, 1000));
	EXPECT_EQ(15U, SpellFormulas::reducedManaCost(20, 5));
	EXPECT_EQ(0U, SpellFormulas::reducedManaCost(20, 25));
	EXPECT_EQ(20U, SpellFormulas::reducedManaCost(20, -5));
}

TEST(SpellFormulasTest, TheRateDividesAndStaysInTheLimits) {
	EXPECT_FLOAT_EQ(1.5f, SpellFormulas::cooldownRate(1.5f));
	EXPECT_FLOAT_EQ(0.1f, SpellFormulas::cooldownRate(0.f));
	EXPECT_FLOAT_EQ(0.1f, SpellFormulas::cooldownRate(-2.f));
	EXPECT_FLOAT_EQ(0.1f, SpellFormulas::cooldownRate(std::numeric_limits<float>::infinity()));
	EXPECT_EQ(666, SpellFormulas::ratedCooldown(1000, 1.5f));
	EXPECT_EQ(maxInt, SpellFormulas::ratedCooldown(maxInt, 0.1f));
	EXPECT_EQ(666, SpellFormulas::pairedCooldown(1000, 1.5f));
	EXPECT_EQ(maxInt, SpellFormulas::pairedCooldown(maxInt, 0.1f));
}

TEST(SpellFormulasTest, ReductionsHaveTheirFloors) {
	EXPECT_EQ(0, SpellFormulas::reducedSpellCooldown(0, -500));
	EXPECT_EQ(3000, SpellFormulas::reducedSpellCooldown(4000, 1000));
	EXPECT_EQ(2000, SpellFormulas::reducedSpellCooldown(4000, 9000));
	EXPECT_EQ(5000, SpellFormulas::reducedSpellCooldown(4000, -1000));
	EXPECT_EQ(maxInt, SpellFormulas::reducedSpellCooldown(maxUnsigned, 0));
	EXPECT_EQ(0, SpellFormulas::reducedGroupCooldown(2000, 9000));
	EXPECT_EQ(1500, SpellFormulas::reducedGroupCooldown(2000, 500));
	EXPECT_EQ(0, SpellFormulas::reducedGroupCooldown(0, -500));
}

TEST(SpellFormulasTest, TheUpgradedGradeIncludesTheRegularOne) {
	EXPECT_EQ(0, SpellFormulas::wheelBoost(5, 7, WheelSpellGrade_t::NONE));
	EXPECT_EQ(5, SpellFormulas::wheelBoost(5, 7, WheelSpellGrade_t::REGULAR));
	EXPECT_EQ(12, SpellFormulas::wheelBoost(5, 7, WheelSpellGrade_t::UPGRADED));
	EXPECT_EQ(12, SpellFormulas::wheelBoost(5, 7, WheelSpellGrade_t::MAX));
}

TEST(SpellFormulasTest, AugmentsRaiseOnlyTheirShare) {
	EXPECT_EQ(-10, SpellFormulas::augmentedAmount(-100, 10, 1.0));
	EXPECT_EQ(-5, SpellFormulas::augmentedAmount(-100, 10, 0.5));
	EXPECT_EQ(0, SpellFormulas::augmentedAmount(9, 10, 1.0));
}

TEST(SpellFormulasTest, WordsMatchTheStartOfTheText) {
	EXPECT_TRUE(SpellFormulas::startsWithWords("ExUrA gran", "exura"));
	EXPECT_FALSE(SpellFormulas::startsWithWords("exu", "exura"));
	EXPECT_TRUE(SpellFormulas::acceptsTextAfterWords("", false));
	EXPECT_TRUE(SpellFormulas::acceptsTextAfterWords(" x", true));
	EXPECT_FALSE(SpellFormulas::acceptsTextAfterWords(" x", false));
	EXPECT_FALSE(SpellFormulas::acceptsTextAfterWords("x", true));
}

TEST(SpellFormulasTest, ParametersAreOneWordOrQuoted) {
	const auto parse = [](std::string_view rest) {
		return SpellFormulas::parseParameter(rest).value_or("<chat>");
	};
	EXPECT_EQ("", parse(""));
	EXPECT_EQ("bob", parse("   bob"));
	EXPECT_EQ("<chat>", parse(" two words"));
	EXPECT_EQ("two words", parse(" \"two words\""));
	EXPECT_EQ("two words", parse(" ignored \"two words"));
	EXPECT_EQ("", parse(" \"\""));
	EXPECT_EQ("<chat>", parse(" \"bob\" now"));
}
