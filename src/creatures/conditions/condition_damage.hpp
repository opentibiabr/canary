/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
#endif

namespace conditions {
	// Which condition leaves which kind of damage. The two directions below come from this list.
	struct DamagePair {
		ConditionType_t condition;
		CombatType_t damage;
	};

	inline constexpr std::array damagePairs {
		DamagePair { CONDITION_POISON, COMBAT_EARTHDAMAGE },
		DamagePair { CONDITION_FIRE, COMBAT_FIREDAMAGE },
		DamagePair { CONDITION_ENERGY, COMBAT_ENERGYDAMAGE },
		DamagePair { CONDITION_BLEEDING, COMBAT_PHYSICALDAMAGE },
		DamagePair { CONDITION_DROWN, COMBAT_DROWNDAMAGE },
		DamagePair { CONDITION_FREEZING, COMBAT_ICEDAMAGE },
		DamagePair { CONDITION_DAZZLED, COMBAT_HOLYDAMAGE },
		DamagePair { CONDITION_CURSED, COMBAT_DEATHDAMAGE },
	};

	inline constexpr auto damageByCondition = [] {
		std::array<CombatType_t, CONDITION_COUNT> result {};
		result.fill(COMBAT_NONE);
		for (const DamagePair &pair : damagePairs) {
			result[pair.condition] = pair.damage;
		}
		return result;
	}();

	inline constexpr auto conditionByDamage = [] {
		std::array<ConditionType_t, COMBAT_COUNT> result {};
		result.fill(CONDITION_NONE);
		for (const DamagePair &pair : damagePairs) {
			result[pair.damage] = pair.condition;
		}
		return result;
	}();

	// COMBAT_NONE when the condition does no damage. Any number is accepted.
	[[nodiscard]] constexpr CombatType_t damageOf(ConditionType_t type) {
		return type < damageByCondition.size() ? damageByCondition[type] : COMBAT_NONE;
	}

	// CONDITION_NONE when no condition does this damage. Any number is accepted.
	[[nodiscard]] constexpr ConditionType_t conditionOf(CombatType_t damage) {
		return damage < conditionByDamage.size() ? conditionByDamage[damage] : CONDITION_NONE;
	}
} // namespace conditions
