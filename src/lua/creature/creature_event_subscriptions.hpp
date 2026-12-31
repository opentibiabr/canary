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
	#include <limits>
	#include <memory>
	#include <vector>
#endif

class CreatureEvent;

enum CreatureEventType_t : uint8_t;

using CreatureEventList = std::vector<std::shared_ptr<CreatureEvent>>;

/**
 * The script events that one creature has, in the order in which it received them.
 *
 * Every hit and every think step ask for the events of a kind, and most creatures have none of it. So a set of the kinds answers that
 * question without a visit to the events, and a creature without events has no memory beyond this object.
 */
class CreatureEventSubscriptions {
public:
	/// Returns false when there is no event or when the creature already has it. A repeated request also takes the present kind of
	/// the event, because a script can have changed it.
	bool add(const std::shared_ptr<CreatureEvent> &event);
	/// Returns false when there is no event or when the creature has none of its kind. It is true also when the creature only has
	/// other events of that kind.
	bool remove(const std::shared_ptr<CreatureEvent> &event);

	/// The events of the kind that have a function now. It is a copy, so a script can change the subscriptions while the events run.
	[[nodiscard]] CreatureEventList select(CreatureEventType_t type) const {
		return hasKind(type) ? copyLoaded(type) : CreatureEventList {};
	}

private:
	/// A script can ask for any number, and a number that is not a kind has no bit.
	[[nodiscard]] static constexpr uint32_t getKindBit(CreatureEventType_t type) {
		const auto position = static_cast<uint8_t>(type);
		return position < std::numeric_limits<uint32_t>::digits ? uint32_t { 1 } << position : 0;
	}
	[[nodiscard]] bool hasKind(CreatureEventType_t type) const {
		return (m_kinds & getKindBit(type)) != 0;
	}
	[[nodiscard]] CreatureEventList copyLoaded(CreatureEventType_t type) const;

	/// The events that wait for a reload to load them again also count.
	uint32_t m_kinds = 0;
	/// It exists only while there are events. A pointer is smaller than the list, and most creatures have no events.
	std::unique_ptr<CreatureEventList> m_events;
};
