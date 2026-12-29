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
	#include <vector>
#endif

namespace CyclopediaConsumablesProtocol {
	struct Entry {
		uint32_t id = 0;
		uint32_t timeLeft = 0;
	};

	[[nodiscard]] constexpr uint32_t remainingSeconds(uint64_t expiresAt, uint64_t now) {
		if (expiresAt <= now) {
			return 0;
		}

		return static_cast<uint32_t>(std::min<uint64_t>(expiresAt - now, std::numeric_limits<uint32_t>::max()));
	}

	inline bool write(NetworkMessage &msg, const std::vector<Entry> &entries) {
		constexpr std::size_t entrySize = sizeof(uint32_t) * 2;
		if (!msg.canAdd(sizeof(uint8_t))) {
			return false;
		}

		std::size_t count = std::min<std::size_t>(entries.size(), std::numeric_limits<uint8_t>::max());
		while (count > 0 && !msg.canAdd(sizeof(uint8_t) + count * entrySize)) {
			--count;
		}
		msg.addByte(static_cast<uint8_t>(count));
		for (std::size_t index = 0; index < count; ++index) {
			msg.add<uint32_t>(entries[index].id);
			msg.add<uint32_t>(entries[index].timeLeft);
		}
		return true;
	}
}
