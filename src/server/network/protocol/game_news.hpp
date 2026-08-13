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

namespace GameNewsProtocol {
	constexpr uint8_t SHOW_OPCODE = 0x98;
	constexpr uint32_t CHECK_LOCAL_NEWS_ENTRY_ID = 0;

	inline void writeCheckLocalNews(NetworkMessage &msg) {
		msg.addByte(SHOW_OPCODE);
		msg.add<uint32_t>(CHECK_LOCAL_NEWS_ENTRY_ID);
		msg.addByte(1);
	}
}
