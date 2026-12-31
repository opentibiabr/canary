/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/global/globalevent.hpp"

#include "creatures/creatures_definitions.hpp"
#include "game/game_definitions.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <iterator>

	#include <fmt/format.h>
#endif

namespace {
	consteval bool hasOneRowPerGlobalEventKind() {
		for (size_t i = 0; i < globalEventKinds.size(); ++i) {
			if (globalEventKinds[i].type != i + 1) {
				return false;
			}
		}
		return globalEventKinds.back().type == GLOBALEVENT_SAVE;
	}
	static_assert(hasOneRowPerGlobalEventKind(), "each kind of global event needs its row, in the order of the enum");
}

GlobalEvent_t getGlobalEventType(std::string_view word) {
	if (word.empty()) {
		return GLOBALEVENT_NONE;
	}
	const auto kind = std::ranges::find(globalEventKinds, asLowerCaseString(std::string(word)), &GlobalEventKind::word);
	return kind != globalEventKinds.end() ? kind->type : GLOBALEVENT_NONE;
}

bool GlobalEvent::bindFunction() {
	return m_function.bindFromStack("GlobalEvent");
}

bool GlobalEvent::executePeriodChange(LightState_t lightState, LightInfo lightInfo) const {
	// onPeriodChange receives lightState, lightLevel
	const auto describe = [this] {
		return fmt::format("[GlobalEvent::executePeriodChange - {}] ", m_name);
	};
	return m_function.callForAnswer(describe, lightState, lightInfo.level);
}

bool GlobalEvent::executeRecord(uint32_t current, uint32_t old) const {
	// onRecord receives current, old
	const auto describe = [this] {
		return fmt::format("[GlobalEvent::executeRecord - {}] ", m_name);
	};
	return m_function.callForAnswer(describe, current, old);
}

bool GlobalEvent::executeEvent() const {
	const auto describe = [this] {
		return fmt::format("[GlobalEvent::executeEvent - {}] ", m_name);
	};
	if (m_type == GLOBALEVENT_NONE || m_type == GLOBALEVENT_TIMER) {
		// onThink and onTime receive the interval
		return m_function.callForAnswer(describe, m_interval);
	}
	// onStartup, onShutdown and onSave receive nothing
	return m_function.callForAnswer(describe);
}

GlobalEvents &GlobalEvents::getInstance() {
	return inject<GlobalEvents>();
}

void GlobalEvents::startup() const {
	runOccasion(GLOBALEVENT_STARTUP);
}

void GlobalEvents::shutdown() const {
	runOccasion(GLOBALEVENT_SHUTDOWN);
}

void GlobalEvents::save() const {
	runOccasion(GLOBALEVENT_SAVE);
}

void GlobalEvents::runOccasion(GlobalEvent_t type) const {
	auto it = m_occasionEvents.begin();
	while (it != m_occasionEvents.end()) {
		if (it->second->getEventType() != type) {
			++it;
			continue;
		}

		// The script can register events or clear them all. So the next event is searched by name after the call, and this one has
		// one more owner while it runs.
		const auto event = it->second;
		event->executeEvent();
		it = m_occasionEvents.upper_bound(event->getName());
	}
}

GlobalEventScheduler* GlobalEvents::findScheduler(GlobalEvent_t type) const {
	switch (type) {
		case GLOBALEVENT_NONE:
			return m_thinkScheduler.get();
		case GLOBALEVENT_TIMER:
			return m_timerScheduler.get();
		default:
			return nullptr;
	}
}

GlobalEventMap GlobalEvents::getEventMap(GlobalEvent_t type) const {
	if (const auto* scheduler = findScheduler(type)) {
		return scheduler->getEvents();
	}

	GlobalEventMap events;
	std::ranges::copy_if(m_occasionEvents, std::inserter(events, events.end()), [type](const auto &entry) {
		return entry.second->getEventType() == type;
	});
	return events;
}

bool GlobalEvents::registerLuaEvent(const std::shared_ptr<GlobalEvent> &globalEvent) {
	const auto &name = globalEvent->getName();
	auto* scheduler = findScheduler(globalEvent->getEventType());
	const auto &events = scheduler ? scheduler->getEvents() : m_occasionEvents;
	if (events.contains(name)) {
		g_logger().warn("Duplicate registered globalevent with name: {}", name);
		return false;
	}

	return scheduler ? scheduler->add(globalEvent) : m_occasionEvents.try_emplace(name, globalEvent).second;
}

void GlobalEvents::clear() {
	m_thinkScheduler->clear();
	m_timerScheduler->clear();
	m_occasionEvents.clear();
}
