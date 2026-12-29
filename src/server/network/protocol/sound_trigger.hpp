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

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

namespace SoundTriggerProtocol {
	enum class Type : uint8_t {
		AMBIENCE_STREAM = 0,
		MUSIC_TEMPLATE = 1,
		NUMERIC_SOUND = 2,
	};

	constexpr uint16_t STOP_MUSIC_TEMPLATE_ID = 0;

	inline void write(NetworkMessage &msg, Type type, uint16_t soundId) {
		msg.addByte(0x85);
		msg.addByte(static_cast<uint8_t>(type));
		msg.add<uint16_t>(soundId);
	}
}
