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
#include "server/server_definitions.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

namespace ImpactTrackerPayload {
	// OTCv8 can report an official operating system, so its version is checked too.
	[[nodiscard]] constexpr bool readsSingleAmount(bool isOtc, bool isOtcr, uint16_t otcV8Version) {
		return isOtc || isOtcr || otcV8Version > 0;
	}

	inline void writeHeal(NetworkMessage &msg, uint32_t amount) {
		msg.addByte(0xCC);
		msg.addByte(ANALYZER_HEAL);
		msg.add<uint32_t>(amount);
	}

	// Client 15.32 reads the two parts of a hit. It adds the first one to the physical damage, the
	// second one to the element, and uses the sum of both for the highest hit.
	inline void writeDamageDealt(NetworkMessage &msg, uint32_t physicalAmount, uint32_t elementalAmount, Cipbia_Elementals_t element) {
		msg.addByte(0xCC);
		msg.addByte(ANALYZER_DAMAGE_DEALT);
		msg.add<uint32_t>(physicalAmount);
		msg.add<uint32_t>(elementalAmount);
		msg.addByte(element);
	}

	// OTClient and OTCv8 still read one amount and its element.
	inline void writeSingleDamageDealt(NetworkMessage &msg, uint32_t amount, Cipbia_Elementals_t element) {
		msg.addByte(0xCC);
		msg.addByte(ANALYZER_DAMAGE_DEALT);
		msg.add<uint32_t>(amount);
		msg.addByte(element);
	}
}
