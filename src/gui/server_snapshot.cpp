/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/server_snapshot.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <utility>

	#include <fmt/format.h>
#endif

namespace gui {
	void SnapshotBoard::publish(ServerSnapshot snapshot) {
		std::shared_ptr<const ServerSnapshot> next = std::make_shared<const ServerSnapshot>(std::move(snapshot));
		// The previous snapshot is released after the lock, by whoever used it last.
		std::scoped_lock lock(mutex);
		current.swap(next);
	}

	std::shared_ptr<const ServerSnapshot> SnapshotBoard::latest() const {
		std::scoped_lock lock(mutex);
		return current;
	}

	std::string formatUptime(uint64_t seconds) {
		const auto days = seconds / 86400;
		const auto clock = fmt::format("{:02}:{:02}:{:02}", seconds / 3600 % 24, seconds / 60 % 60, seconds % 60);
		return days > 0 ? fmt::format("{}d {}", days, clock) : clock;
	}
}
