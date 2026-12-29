/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "enums/show_message_dialog.hpp"
#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <string>
#endif

namespace MessageDialogPayload {
	constexpr uint8_t OPCODE = 0xED;

	inline void write(NetworkMessage &msg, ShowMessageDialogType type, const std::string &message) {
		msg.addByte(OPCODE);
		msg.addByte(static_cast<uint8_t>(type));
		msg.addString(message);
	}
}
