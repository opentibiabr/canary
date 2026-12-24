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
}
