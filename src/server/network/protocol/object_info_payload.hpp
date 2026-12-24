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
	#include <cstddef>
	#include <cstdint>
	#include <optional>
	#include <span>
	#include <string>
	#include <vector>
#endif

class NetworkMessage;

namespace ObjectInfoPayload {
	inline constexpr uint8_t REQUEST_OPCODE = 0xF3;
	inline constexpr uint8_t RESPONSE_OPCODE = 0xF4;

	struct RequestEntry {
		uint16_t id = 0;
		uint8_t data = 0;
	};

	struct ResponseEntry {
		uint16_t id = 0;
		uint8_t data = 0;
		std::string name;
	};

	[[nodiscard]] std::optional<std::vector<RequestEntry>> readRequest(NetworkMessage &msg);
	[[nodiscard]] bool writeResponse(NetworkMessage &msg, std::span<const ResponseEntry> entries);
}
