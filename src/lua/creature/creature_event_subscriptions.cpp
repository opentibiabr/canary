/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creature_event_subscriptions.hpp"

#include "lua/creature/creatureevent.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

bool CreatureEventSubscriptions::add(const std::shared_ptr<CreatureEvent> &event) {
	if (!event) {
		return false;
	}

	if (!m_events) {
		m_events = std::make_unique<CreatureEventList>();
	}
	// Also for an event that is already here: a script can have changed its kind, and then it runs as the new one.
	m_kinds |= getKindBit(event->getEventType());
	if (std::ranges::find(*m_events, event) != m_events->end()) {
		return false;
	}

	m_events->push_back(event);
	return true;
}

bool CreatureEventSubscriptions::remove(const std::shared_ptr<CreatureEvent> &event) {
	if (!event || !hasKind(event->getEventType())) {
		return false;
	}

	const auto type = event->getEventType();
	std::erase(*m_events, event);
	// The other kinds stay as they are: an event whose kind changed must not start to run because a different one was removed.
	if (std::ranges::none_of(*m_events, [type](const auto &remaining) { return remaining->getEventType() == type; })) {
		m_kinds &= ~getKindBit(type);
	}
	// A kind can stay without events after such a change, and then the list is still needed.
	if (m_kinds == 0 && m_events->empty()) {
		m_events.reset();
	}
	return true;
}

CreatureEventList CreatureEventSubscriptions::copyLoaded(CreatureEventType_t type) const {
	CreatureEventList events;
	for (const auto &event : *m_events) {
		if (event->getEventType() != type || !event->isLoaded()) {
			continue;
		}
		if (events.empty()) {
			// The size of all of them is enough for any kind, so there is only one allocation.
			events.reserve(m_events->size());
		}
		events.push_back(event);
	}
	return events;
}
