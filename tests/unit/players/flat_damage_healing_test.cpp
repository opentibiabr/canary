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
