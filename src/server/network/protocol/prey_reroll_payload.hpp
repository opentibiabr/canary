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
	#include <algorithm>
	#include <cstdint>
	#include <limits>
#endif

namespace PreyRerollPayload {
	[[nodiscard]] constexpr uint32_t remainingSeconds(int64_t deadlineMilliseconds, int64_t nowMilliseconds) {
		if (deadlineMilliseconds <= nowMilliseconds) {
			return 0;
		}

		const uint64_t remainingMilliseconds = static_cast<uint64_t>(deadlineMilliseconds) - static_cast<uint64_t>(nowMilliseconds);
		return static_cast<uint32_t>(std::min<uint64_t>(remainingMilliseconds / 1000, std::numeric_limits<uint32_t>::max()));
	}

	[[nodiscard]] constexpr uint16_t legacyRemainingMinutes(int64_t deadlineMilliseconds, int64_t nowMilliseconds) {
		const uint32_t minutes = remainingSeconds(deadlineMilliseconds, nowMilliseconds) / 60;
		return static_cast<uint16_t>(std::min<uint32_t>(minutes, std::numeric_limits<uint16_t>::max()));
	}
}
