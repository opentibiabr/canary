/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/network/message/networkmessage.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cstdint>
	#include <limits>
	#include <span>
#endif

namespace PlayerSkillsProtocol {
	struct MagicSkillBoost {
		Cipbia_Elementals_t element = CIPBIA_ELEMENTAL_UNDEFINED;
		int32_t value = 0;
	};

	[[nodiscard]] inline bool isSerializableMagicSkillBoost(const MagicSkillBoost &boost) {
		return boost.element != CIPBIA_ELEMENTAL_UNDEFINED && boost.value > 0;
	}

	inline void writeMagicSkillBoosts(NetworkMessage &msg, std::span<const MagicSkillBoost> boosts) {
		constexpr auto maxBoostCount = static_cast<size_t>(std::numeric_limits<uint8_t>::max());
		size_t count = 0;
		for (const auto &boost : boosts) {
			if (!isSerializableMagicSkillBoost(boost)) {
				continue;
			}

			++count;
			if (count == maxBoostCount) {
				break;
			}
		}

		msg.addByte(static_cast<uint8_t>(count));
		size_t written = 0;
		for (const auto &boost : boosts) {
			if (!isSerializableMagicSkillBoost(boost)) {
				continue;
			}

			if (written == count) {
				break;
			}

			msg.addByte(static_cast<uint8_t>(boost.element));
			msg.add<uint16_t>(static_cast<uint16_t>(std::min<int32_t>(boost.value, std::numeric_limits<uint16_t>::max())));
			++written;
		}
	}
}
