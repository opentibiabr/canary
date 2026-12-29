/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <limits>
#endif

// Which conditions a player cannot receive now: the ones that the items suppress, the ones that came a short time ago and
// the ones that a cleanse or a fear left protected. Times are in milliseconds.
class ConditionProtection final {
public:
	// Each item that suppresses a type counts once.
	void suppress(ConditionType_t type) {
		if (type == CONDITION_NONE || type >= m_entries.size()) {
			return;
		}
		if (auto &count = m_entries[type].suppressors; count < std::numeric_limits<uint8_t>::max()) {
			++count;
		}
	}
	void release(ConditionType_t type) {
		if (isSuppressed(type)) {
			--m_entries[type].suppressors;
		}
	}

	// Combat gave the condition. Only the types with a delay in the rules remember it.
	void received(ConditionType_t type, int64_t now);
	[[nodiscard]] bool isSuppressed(ConditionType_t type) const {
		return type < m_entries.size() && m_entries[type].suppressors > 0;
	}
	[[nodiscard]] bool wasReceivedWithin(ConditionType_t type, int64_t now, uint64_t interval) const {
		if (type >= m_entries.size()) {
			return false;
		}
		const int64_t time = m_entries[type].receivedAt;
		// A clock that goes back does not count as a short time.
		return time > 0 && now >= time && static_cast<uint64_t>(now - time) < interval;
	}

	void protectUntil(ConditionType_t type, int64_t time) {
		if (type < m_entries.size()) {
			m_entries[type].protectedUntil = time;
		}
	}
	[[nodiscard]] bool isProtected(ConditionType_t type, int64_t now) const {
		return type < m_entries.size() && now <= m_entries[type].protectedUntil;
	}

private:
	struct Entry {
		int64_t receivedAt = 0;
		int64_t protectedUntil = 0;
		uint8_t suppressors = 0;
	};

	std::array<Entry, CONDITION_COUNT> m_entries {};
};
