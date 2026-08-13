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
	#include <algorithm>
	#include <cstddef>
	#include <cstdint>
	#include <limits>
	#include <optional>
#endif

namespace ForgeHistoryPayload {
	struct Request {
		uint16_t currentPage;
		uint8_t entriesPerPage;
	};

	struct Page {
		uint16_t currentPage;
		uint16_t totalPages;
		size_t newestEntryOffset;
		size_t entryCount;
	};

	[[nodiscard]] inline std::optional<Request> read(NetworkMessage &msg) {
		constexpr int32_t payloadSize = sizeof(uint16_t) + sizeof(uint8_t);
		if (!msg.canRead(payloadSize)) {
			return std::nullopt;
		}

		Request request {
			.currentPage = msg.get<uint16_t>(),
			.entriesPerPage = msg.getByte(),
		};
		if (request.entriesPerPage == 0) {
			return std::nullopt;
		}

		return request;
	}

	[[nodiscard]] inline Page paginate(size_t totalEntries, uint16_t requestedPage, uint8_t entriesPerPage) {
		const size_t calculatedPages = totalEntries == 0 ? 1 : (totalEntries - 1) / entriesPerPage + 1;
		const auto totalPages = static_cast<uint16_t>(std::min<size_t>(calculatedPages, std::numeric_limits<uint16_t>::max()));
		const auto currentPage = std::min<uint16_t>(requestedPage, totalPages - 1);
		const size_t newestEntryOffset = static_cast<size_t>(currentPage) * entriesPerPage;
		const size_t remainingEntries = totalEntries > newestEntryOffset ? totalEntries - newestEntryOffset : 0;

		return Page {
			.currentPage = currentPage,
			.totalPages = totalPages,
			.newestEntryOffset = newestEntryOffset,
			.entryCount = std::min<size_t>(remainingEntries, entriesPerPage),
		};
	}

	inline void writeHeader(NetworkMessage &msg, const Page &page) {
		msg.addByte(0x88);
		msg.add<uint16_t>(page.currentPage);
		msg.add<uint16_t>(page.totalPages);
		msg.addByte(static_cast<uint8_t>(page.entryCount));
	}

	inline void writeTimestamp(NetworkMessage &msg, uint64_t createdAtMilliseconds) {
		const auto createdAtSeconds = std::min<uint64_t>(
			createdAtMilliseconds / 1000,
			std::numeric_limits<uint32_t>::max()
		);
		msg.add<uint32_t>(static_cast<uint32_t>(createdAtSeconds));
	}
}
