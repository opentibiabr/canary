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
	#include <cstddef>
	#include <cstdint>
	#include <limits>
	#include <optional>
#endif

namespace InventoryIdsPayload {
	static constexpr uint8_t OPCODE = 0xF5;

	enum class AddRecordResult : uint8_t {
		Added,
		InvalidCount,
		MessageFull,
		CountLimit,
	};

	[[nodiscard]] constexpr std::optional<size_t> encodedCountSize(uint32_t count) {
		if (count < 0x40) {
			return 1;
		}
		if (count < 0x4000) {
			return 2;
		}
		if (count < 0x40000000) {
			return 4;
		}
		return std::nullopt;
	}

	class Writer final {
	public:
		explicit Writer(NetworkMessage &message) :
			msg(message) {
			msg.addByte(OPCODE);
			countPosition = msg.getBufferPosition();
			msg.skipBytes(sizeof(uint16_t));
		}

		[[nodiscard]] AddRecordResult add(uint16_t itemId, uint8_t tier, uint32_t amount) {
			if (recordCount == std::numeric_limits<uint16_t>::max()) {
				return AddRecordResult::CountLimit;
			}

			const auto countSize = encodedCountSize(amount);
			if (!countSize) {
				return AddRecordResult::InvalidCount;
			}

			constexpr size_t itemIdentitySize = sizeof(uint16_t) + sizeof(uint8_t);
			if (!msg.canAdd(itemIdentitySize + *countSize)) {
				return AddRecordResult::MessageFull;
			}

			const auto recordPosition = msg.getBufferPosition();
			const auto recordLength = msg.getLength();
			msg.add<uint16_t>(itemId);
			msg.addByte(tier);
			if (!msg.writeCount(amount)) {
				msg.setBufferPosition(recordPosition);
				msg.setLength(recordLength);
				return AddRecordResult::MessageFull;
			}

			++recordCount;
			return AddRecordResult::Added;
		}

		void finish() {
			if (finished) {
				return;
			}

			const auto endPosition = msg.getBufferPosition();
			msg.setBufferPosition(countPosition);
			msg.add<uint16_t>(recordCount);
			msg.setBufferPosition(endPosition);
			finished = true;
		}

		[[nodiscard]] uint16_t count() const {
			return recordCount;
		}

	private:
		NetworkMessage &msg;
		NetworkMessage::MsgSize_t countPosition = 0;
		uint16_t recordCount = 0;
		bool finished = false;
	};
}
