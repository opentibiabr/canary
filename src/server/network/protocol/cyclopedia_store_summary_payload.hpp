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
#include "server/network/protocol/protocol_profile.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cstddef>
	#include <cstdint>
	#include <limits>
	#include <string>
	#include <vector>
#endif

namespace CyclopediaStoreSummaryProtocol {
	struct AccessState {
		uint8_t preySlots = 0;
		uint16_t preyWildcards = 0;
		bool permanentWeeklyTaskExpansion = false;
		uint16_t collectionTokens = 0;
		bool charmExpansion = false;
		uint16_t hirelings = 0;
	};

	struct HouseItem {
		uint16_t id = 0;
		std::string name;
		uint16_t count = 0;
	};

	[[nodiscard]] inline bool supports(const ProtocolProfile* profile) {
		return profile && profile->hasFeature(ProtocolFeature::CurrentPayload);
	}

	[[nodiscard]] constexpr uint8_t toUint8(uint16_t value) {
		return static_cast<uint8_t>(std::min<uint16_t>(value, std::numeric_limits<uint8_t>::max()));
	}

	inline void writeAccessState(NetworkMessage &msg, const AccessState &state) {
		msg.addByte(state.preySlots);
		msg.addByte(toUint8(state.preyWildcards));
		msg.addByte(state.permanentWeeklyTaskExpansion ? 0x01 : 0x00);
		msg.addByte(toUint8(state.collectionTokens));
		msg.addByte(state.charmExpansion ? 0x01 : 0x00);
		msg.addByte(toUint8(state.hirelings));
	}

	[[nodiscard]] inline bool writeHouseItems(NetworkMessage &msg, const std::vector<HouseItem> &items) {
		if (!msg.canAdd(sizeof(uint16_t))) {
			return false;
		}

		const auto countPosition = msg.getBufferPosition();
		msg.skipBytes(sizeof(uint16_t));
		uint16_t count = 0;
		for (const auto &item : items) {
			if (count == std::numeric_limits<uint16_t>::max()) {
				break;
			}

			if (item.name.size() > std::numeric_limits<uint16_t>::max()) {
				continue;
			}

			const std::size_t recordSize = sizeof(uint16_t) + sizeof(uint16_t) + item.name.size() + sizeof(uint8_t);
			if (!msg.canAdd(recordSize)) {
				break;
			}

			msg.add<uint16_t>(item.id);
			msg.addString(item.name);
			msg.addByte(toUint8(item.count));
			++count;
		}

		const auto endPosition = msg.getBufferPosition();
		msg.setBufferPosition(countPosition);
		msg.add<uint16_t>(count);
		msg.setBufferPosition(endPosition);
		return true;
	}
}
