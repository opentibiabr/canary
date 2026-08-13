/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <cstdint>
	#include <limits>
#endif

#include "creatures/creatures_definitions.hpp"

namespace WeaponProficiencyHoming {
	constexpr int32_t ROLL_SCALE = 1'000'000;

	[[nodiscard]] inline bool isEligibleSpell(bool aggressive, CombatType_t combatType, bool hasInstantSpell, bool hasRuneSpell) {
		return aggressive
			&& hasInstantSpell
			&& !hasRuneSpell
			&& combatType != COMBAT_NONE
			&& combatType != COMBAT_HEALING
			&& combatType != COMBAT_MANADRAIN;
	}

	[[nodiscard]] inline int32_t chanceThreshold(double probability) {
		if (!std::isfinite(probability) || probability <= 0.0) {
			return 0;
		}

		const double boundedProbability = std::min(probability, 1.0);
		return static_cast<int32_t>(std::round(boundedProbability * ROLL_SCALE));
	}

	[[nodiscard]] inline bool shouldTrigger(double probability, int32_t roll) {
		return roll > 0
			&& roll <= ROLL_SCALE
			&& roll <= chanceThreshold(probability);
	}

	[[nodiscard]] inline bool isAlternativeTarget(uint32_t candidateId, uint32_t originalTargetId) {
		return originalTargetId == 0 || candidateId != originalTargetId;
	}

	[[nodiscard]] inline int32_t calculateDamage(uint32_t playerLevel, double multiplier) {
		if (playerLevel == 0 || !std::isfinite(multiplier) || multiplier <= 0.0) {
			return 0;
		}

		const double rawDamage = static_cast<double>(playerLevel) * multiplier;
		const double maximumDamage = static_cast<double>(std::numeric_limits<int32_t>::max());
		if (rawDamage >= maximumDamage) {
			return -std::numeric_limits<int32_t>::max();
		}

		const auto roundedDamage = static_cast<int32_t>(std::round(rawDamage));
		return roundedDamage > 0 ? -roundedDamage : 0;
	}
}
