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
	#include <chrono>
	#include <ctime>
	#include <optional>
#endif

namespace gui {
	/** Empty when the time cannot be represented in local time. */
	[[nodiscard]] inline std::optional<std::tm> toLocalTime(std::chrono::system_clock::time_point time) {
		const auto seconds = std::chrono::system_clock::to_time_t(time);
		std::tm local {};
#ifdef _WIN32
		const bool converted = localtime_s(&local, &seconds) == 0;
#else
		const bool converted = localtime_r(&seconds, &local) != nullptr;
#endif
		return converted ? std::optional(local) : std::nullopt;
	}
}
