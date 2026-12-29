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

namespace ImbuingDialogPayload {
	// Required by the Scroll wire layout, but discarded by the official handlers
	// from the feature's first 15.11 release through 15.30.
	constexpr bool LEGACY_SCROLL_COMPATIBILITY_FLAG = false;

	inline void writeHeader(NetworkMessage &msg, uint8_t action, bool scrollIsAvailable) {
		msg.addByte(action);
		msg.addByte(scrollIsAvailable ? 0x01 : 0x00);
	}

	inline void writeScrollState(NetworkMessage &msg, bool hasAvailableSpace) {
		msg.addByte(hasAvailableSpace ? 0x01 : 0x00);
		msg.addByte(LEGACY_SCROLL_COMPATIBILITY_FLAG ? 0x01 : 0x00);
	}
}
