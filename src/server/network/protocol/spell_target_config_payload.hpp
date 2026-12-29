/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <optional>
	#include <vector>
#endif

#include "server/network/message/networkmessage.hpp"

namespace SpellTargetConfigPayload {
	struct Entry {
		uint16_t spellId;
		bool enabled;
	};

	[[nodiscard]] inline std::optional<std::vector<Entry>> read(NetworkMessage &msg) {
		if (!msg.canRead(1)) {
			return std::nullopt;
		}

		const uint8_t count = msg.getByte(true);
		constexpr int32_t entrySize = sizeof(uint16_t) + sizeof(uint8_t);
		if (!msg.canRead(static_cast<int32_t>(count) * entrySize)) {
			return std::nullopt;
		}

		std::vector<Entry> entries;
		entries.reserve(count);
		for (uint8_t index = 0; index < count; ++index) {
			const uint16_t spellId = msg.get<uint16_t>();
			const uint8_t rawEnabled = msg.getByte(true);
			entries.emplace_back(Entry {
				.spellId = spellId,
				.enabled = rawEnabled != 0,
			});
		}

		return entries;
	}
}
