/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/movement/position.hpp"
#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

namespace GraphicalEffectsProtocol {
	enum class RecordType : uint8_t {
		END = 0,
		SOUND = 6,
		TIMED_SOUND = 7,
	};

	enum class SoundTiming : uint8_t {
		IMMEDIATE = 0,
		DELAYED = 1,
	};

	inline void writeHeader(NetworkMessage &msg, const Position &position) {
		msg.addByte(0x83);
		msg.addPosition(position);
	}

	inline void writeSound(NetworkMessage &msg, uint8_t source, uint16_t soundId) {
		msg.addByte(static_cast<uint8_t>(RecordType::SOUND));
		msg.addByte(source);
		msg.add<uint16_t>(soundId);
	}

	inline void writeTimedSound(NetworkMessage &msg, SoundTiming timing, uint8_t source, uint16_t soundId) {
		msg.addByte(static_cast<uint8_t>(RecordType::TIMED_SOUND));
		msg.addByte(static_cast<uint8_t>(timing));
		msg.addByte(source);
		msg.add<uint16_t>(soundId);
	}

	inline void writeEnd(NetworkMessage &msg) {
		msg.addByte(static_cast<uint8_t>(RecordType::END));
	}
}
