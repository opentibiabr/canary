/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/level_costs.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <limits>
#endif

namespace {
	constexpr uint32_t lastStep = std::numeric_limits<uint32_t>::max();

	// The table of LevelCosts keeps this number of steps. The tests look at both sides of its end.
	constexpr uint32_t tableSteps = 1000;
}

TEST(LevelCostsTest, TheMultiplierHasThePrecisionOfAFloat) {
	// With the same multipliers in double precision these would be 70, 90, 42, 2240 and 2080.
	EXPECT_EQ(LevelCosts(50, 1.4f).getCost(1), 69U);
	EXPECT_EQ(LevelCosts(50, 1.8f).getCost(1), 89U);
	EXPECT_EQ(LevelCosts(30, 1.4f).getCost(1), 41U);
	EXPECT_EQ(LevelCosts(1600, 1.4f).getCost(1), 2239U);
	EXPECT_EQ(LevelCosts(1600, 1.3f).getCost(1), 2079U);
	EXPECT_EQ(LevelCosts(20, 1.1f).getCost(89), 96600U);
}

TEST(LevelCostsTest, TheTotalIsTheSumOfTheStepsWithoutDecimals) {
	const LevelCosts costs(50, 1.5f);
	absl::uint128 sum = 0;
	for (uint32_t step = 0; step < 60; ++step) {
		sum += costs.getCost(step);
		EXPECT_EQ(costs.getTotal(step), sum) << step;
	}
}

TEST(LevelCostsTest, TheTotalCanNeedMoreThan64Bits) {
	const LevelCosts costs(1U << 31, 2.0f);

	EXPECT_EQ(costs.getCost(32), uint64_t(1) << 63);
	EXPECT_EQ(costs.getTotal(32), (absl::uint128(1) << 64) - (absl::uint128(1) << 31));
}

TEST(LevelCostsTest, TheProgressionEndsAtTheFirstCostThatDoesNotFit) {
	const LevelCosts costs(1U << 31, 2.0f);
	const auto total = costs.getTotal(32);

	// 2^64 needs 65 bits.
	for (const uint32_t step : { 33U, 34U, tableSteps, lastStep }) {
		EXPECT_EQ(costs.getCost(step), 0U) << step;
		EXPECT_EQ(costs.getTotal(step), total) << step;
	}
}

TEST(LevelCostsTest, WithoutABaseOrAMultiplierThereIsNothingToPay) {
	for (const LevelCosts &costs : { LevelCosts(), LevelCosts(0, 2.0f), LevelCosts(0, 0.0f) }) {
		for (const uint32_t step : { 0U, 1U, lastStep }) {
			EXPECT_EQ(costs.getCost(step), 0U) << step;
			EXPECT_EQ(costs.getTotal(step), absl::uint128(0)) << step;
		}
	}
}

TEST(LevelCostsTest, OnlyTheFirstStepCostsWhenTheMultiplierIsWrong) {
	constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();
	constexpr float largest = std::numeric_limits<float>::max();
	for (const float multiplier : { 0.0f, -2.0f, notANumber, largest }) {
		const LevelCosts costs(50, multiplier);
		EXPECT_EQ(costs.getCost(0), 50U) << multiplier;
		for (const uint32_t step : { 1U, 2U, tableSteps, lastStep }) {
			EXPECT_EQ(costs.getCost(step), 0U) << multiplier << ' ' << step;
			EXPECT_EQ(costs.getTotal(step), absl::uint128(50)) << multiplier << ' ' << step;
		}
	}
}

TEST(LevelCostsTest, AMultiplierBelowOneEndsWhenTheCostIsLessThanOne) {
	const LevelCosts costs(50, 0.5f);

	// 50, 25, 12, 6, 3 and 1.
	EXPECT_EQ(costs.getCost(5), 1U);
	EXPECT_EQ(costs.getCost(6), 0U);
	EXPECT_EQ(costs.getTotal(lastStep), absl::uint128(97));
}

TEST(LevelCostsTest, AMultiplierOfOneCostsTheSameForever) {
	const LevelCosts costs(50, 1.0f);
	for (const uint32_t step : { 0U, tableSteps - 1, tableSteps, tableSteps + 1, lastStep }) {
		EXPECT_EQ(costs.getCost(step), 50U) << step;
		EXPECT_EQ(costs.getTotal(step), absl::uint128(50) * (absl::uint128(step) + 1)) << step;
	}
}

TEST(LevelCostsTest, TheStepsAfterTheTableContinueTheProgression) {
	for (const float multiplier : { 1.001f, 0.9995f }) {
		const LevelCosts costs(1600, multiplier);
		auto total = costs.getTotal(tableSteps - 1);
		for (uint32_t step = tableSteps; step < tableSteps + 50; ++step) {
			ASSERT_GT(costs.getCost(step), 0U) << multiplier;
			total += costs.getCost(step);
			EXPECT_EQ(costs.getTotal(step), total) << multiplier << ' ' << step;
		}
	}
}

TEST(LevelCostsTest, ALongProgressionAlsoEnds) {
	for (const float multiplier : { 1.01f, 0.999f }) {
		const LevelCosts costs(1600, multiplier);
		EXPECT_EQ(costs.getCost(lastStep), 0U) << multiplier;
		EXPECT_EQ(costs.getTotal(lastStep), costs.getTotal(100000)) << multiplier;
	}
}
