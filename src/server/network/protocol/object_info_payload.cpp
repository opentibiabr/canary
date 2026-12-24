/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/object_info_payload.hpp"

#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
#endif

std::optional<std::vector<ObjectInfoPayload::RequestEntry>> ObjectInfoPayload::readRequest(NetworkMessage &msg) {
	const auto initialPosition = msg.getBufferPosition();
	const auto reject = [&msg, initialPosition]() -> std::optional<std::vector<RequestEntry>> {
		msg.setBufferPosition(initialPosition);
		return std::nullopt;
	};

	if (!msg.canRead(sizeof(uint8_t))) {
		return reject();
	}

	const auto count = msg.getByte(true);
	constexpr size_t entrySize = sizeof(uint16_t) + sizeof(uint8_t);
	const auto expectedBodySize = static_cast<size_t>(count) * entrySize;
	if (!msg.canRead(static_cast<int32_t>(expectedBodySize))
	    || msg.canRead(static_cast<int32_t>(expectedBodySize + 1))) {
		return reject();
	}

	std::vector<RequestEntry> entries;
	entries.reserve(count);
	for (uint16_t index = 0; index < count; ++index) {
		entries.emplace_back(RequestEntry {
			.id = msg.get<uint16_t>(),
			.data = msg.getByte(true),
		});
	}
	return entries;
}

bool ObjectInfoPayload::writeResponse(NetworkMessage &msg, std::span<const ResponseEntry> entries) {
	if (entries.size() > std::numeric_limits<uint8_t>::max()) {
		return false;
	}

	size_t requiredSize = sizeof(uint8_t) + sizeof(uint8_t);
	for (const auto &entry : entries) {
		if (entry.name.size() > std::numeric_limits<uint16_t>::max()) {
			return false;
		}

		const size_t recordSize = sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint16_t) + entry.name.size();
		if (recordSize > std::numeric_limits<size_t>::max() - requiredSize) {
			return false;
		}
		requiredSize += recordSize;
	}

	if (!msg.canAdd(requiredSize)) {
		return false;
	}

	msg.addByte(RESPONSE_OPCODE);
	msg.addByte(static_cast<uint8_t>(entries.size()));
	for (const auto &entry : entries) {
		msg.add<uint16_t>(entry.id);
		msg.addByte(entry.data);
		msg.addString(entry.name);
	}
	return true;
}
