/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/players/flat_damage_healing.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cstdint>
#endif

namespace OffenceStatsPayload {
	[[nodiscard]] constexpr double getStrikeEnhancementCritical(bool isCriticalHitChance, bool isActive) {
		return isCriticalHitChance && isActive ? 0.05 : 0.0;
	}

	[[nodiscard]] constexpr double getElementalDamageConversion(int32_t elementalAttack, int32_t totalAttack) {
		if (elementalAttack <= 0 || totalAttack <= 0) {
			return 0.0;
		}

		return std::clamp(elementalAttack / static_cast<double>(totalAttack), 0.0, 1.0);
	}

	template <typename Message>
	void writeFlatDamageHealing(Message &message, const FlatDamageHealing::Stats &stats) {
		message.template add<uint16_t>(stats.total);
		message.template add<uint16_t>(stats.base);
		message.template add<uint16_t>(stats.wheel);
	}
}
