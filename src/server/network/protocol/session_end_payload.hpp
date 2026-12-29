/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/server_definitions.hpp"

namespace SessionEndProtocol {
	template <typename Message>
	inline void write(Message &msg, SessionEndInformations information) {
		msg.addByte(0x18);
		msg.addByte(static_cast<uint8_t>(information));
	}
}
