/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <cstdint>
	#include <limits>
#endif

namespace FlatDamageHealing {
	struct Stats {
		uint16_t total = 0;
		uint16_t base = 0;
		uint16_t wheel = 0;
	};

	[[nodiscard]] constexpr uint16_t calculateBase(uint32_t level) {
		constexpr uint64_t bonusPerTier = 100;
		constexpr uint64_t maxValue = std::numeric_limits<uint16_t>::max();

		uint64_t remainingLevels = level;
		uint64_t divisor = 5;
		uint64_t bonus = 0;
		while (remainingLevels > 0) {
			const uint64_t tierWidth = bonusPerTier * divisor;
			if (remainingLevels <= tierWidth) {
				bonus += remainingLevels / divisor;
				break;
			}

			bonus += bonusPerTier;
			if (bonus >= maxValue) {
				return std::numeric_limits<uint16_t>::max();
			}

			remainingLevels -= tierWidth;
			++divisor;
		}

		return static_cast<uint16_t>(std::min(bonus, maxValue));
	}

	[[nodiscard]] constexpr Stats calculate(uint32_t level, int32_t wheelBonus) {
		constexpr int64_t maxValue = std::numeric_limits<uint16_t>::max();
		const auto base = calculateBase(level);
		const auto wheel = static_cast<uint16_t>(std::clamp<int64_t>(wheelBonus, 0, maxValue));
		const auto total = static_cast<uint16_t>(std::min<uint64_t>(static_cast<uint64_t>(base) + wheel, maxValue));
		return { total, base, wheel };
	}

	// Share (0 to 1) of a rolled damage or healing that a "base damage" or "base healing" augment raises.
	// The flat part that comes from the level is not base damage, so the augment must leave it out.
	[[nodiscard]] constexpr double augmentableShare(int64_t amount, uint16_t levelPart) {
		const int64_t total = amount < 0 ? -amount : amount;
		if (total <= levelPart) {
			return 0.0;
		}
		return static_cast<double>(total - levelPart) / static_cast<double>(total);
	}

	// The share after a bonus without level part raised the amount.
	[[nodiscard]] constexpr double augmentableShareAfterBonus(double share, int64_t amountBefore, int64_t amountAfter) {
		if (amountAfter == 0) {
			return share;
		}
		return (static_cast<double>(amountBefore) * share + static_cast<double>(amountAfter - amountBefore)) / static_cast<double>(amountAfter);
	}

	// Drops the fraction. A whole number that the floating point math left just below itself keeps its last point.
	[[nodiscard]] inline int32_t wholePart(double amount) {
		constexpr double tolerance = 1e-6;
		return static_cast<int32_t>(amount + std::copysign(tolerance, amount));
	}
}
