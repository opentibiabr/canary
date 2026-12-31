/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/global/global_event_scheduler.hpp"

#include "game/scheduling/dispatcher.hpp"
#include "lib/logging/logger.hpp"
#include "lua/global/globalevent.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <chrono>
	#include <limits>
	#include <optional>
	#include <utility>
#endif

namespace {
	constexpr int64_t maxDelay = std::numeric_limits<uint32_t>::max();
	constexpr int64_t millisecondsPerSecond = 1000;
	constexpr int64_t secondsPerDay = 24 * 60 * 60;
}

constinit const GlobalEventScheduler::Rules GlobalEventScheduler::thinkRules {
	.name = "think",
	.context = "GlobalEvents::think",
	// The clock of the dispatcher, which does not move while the events run.
	.getNow = [] { return OTSYS_TIME(); },
	.getPeriod = [](const GlobalEvent &event) { return int64_t { event.getInterval() }; },
	.toDelay = [](int64_t wait) { return static_cast<uint32_t>(std::clamp<int64_t>(wait, 0, maxDelay)); },
	.run = [](const GlobalEvent &event) {
		g_logger().trace("[GlobalEvents::think] - Executing event: {}", event.getName());
		if (!event.executeEvent()) {
			g_logger().error("[GlobalEvents::think] - Failed to execute event: {}", event.getName());
		}
		return true; },
};

constinit const GlobalEventScheduler::Rules GlobalEventScheduler::timerRules {
	.name = "timer",
	.context = "GlobalEvents::timer",
	.getNow = [] {
		const auto now = std::chrono::system_clock::now().time_since_epoch();
		return int64_t { std::chrono::duration_cast<std::chrono::seconds>(now).count() }; },
	.getPeriod = [](const GlobalEvent &) { return secondsPerDay; },
	.toDelay = [](int64_t wait) {
		// A wait that does not fit in milliseconds becomes the longest one, and the event is then looked at again.
		return static_cast<uint32_t>(wait > maxDelay / millisecondsPerSecond ? maxDelay : std::max<int64_t>(wait, 1) * millisecondsPerSecond); },
	.run = [](const GlobalEvent &event) { return event.executeEvent(); },
};

bool GlobalEventScheduler::add(const std::shared_ptr<GlobalEvent> &event) {
	const auto [it, isNew] = m_events.try_emplace(event->getName(), event);
	if (!isNew) {
		return false;
	}

	// A pending wake-up looks at this event too, so it is not brought forward.
	if (m_wakeUpId == 0 && !schedule(SCHEDULER_MINTICKS)) {
		m_events.erase(it);
		g_logger().warn("[GlobalEvents::registerLuaEvent] Failed to schedule {} event {}", m_rules.name, event->getName());
		return false;
	}
	return true;
}

void GlobalEventScheduler::clear() {
	if (const auto wakeUpId = std::exchange(m_wakeUpId, 0); wakeUpId != 0) {
		g_dispatcher().stopEvent(wakeUpId);
	}
	m_events.clear();
	++m_clearCount;
}

void GlobalEventScheduler::wakeUp() {
	m_wakeUpId = 0;

	const auto now = m_rules.getNow();
	const auto clearCount = m_clearCount;
	std::optional<int64_t> nextWait;
	const auto wakeUpWithin = [&nextWait](int64_t wait) {
		nextWait = std::min(wait, nextWait.value_or(wait));
	};

	for (auto it = m_events.begin(); it != m_events.end();) {
		if (const auto wait = it->second->getNextExecution() - now; wait > 0) {
			wakeUpWithin(wait);
			++it;
			continue;
		}

		// The script can clear the scheduler, so the event needs one more owner while it runs.
		const auto event = it->second;
		const bool stays = m_rules.run(*event);
		if (m_clearCount != clearCount) {
			// The events of this pass are gone, and `it` with them. New ones already asked for their own wake-up.
			return;
		}
		if (!stays) {
			it = m_events.erase(it);
			continue;
		}

		// The next moment comes from the one that was planned and not from the clock, so an event that is late runs again in each
		// wake-up until it is not late anymore. A late event still asks for a whole period.
		const auto period = m_rules.getPeriod(*event);
		event->setNextExecution(event->getNextExecution() + period);
		wakeUpWithin(period);
		++it;
	}

	// When a script registered an event in this pass, its wake-up is already pending and looks at all of them.
	// A server that is closing refuses it too, and then there is nothing to report.
	if (m_wakeUpId == 0 && nextWait && !schedule(m_rules.toDelay(*nextWait)) && !g_dispatcher().isShuttingDown()) {
		g_logger().warn("[{}] Failed to reschedule {} events", m_rules.context, m_rules.name);
	}
}

bool GlobalEventScheduler::schedule(uint32_t delay) {
	m_wakeUpId = DispatcherPolicy::scheduleWithFallbackLane(
		[this, delay](DispatcherLane lane) {
			const auto wakeUpScheduler = [scheduler = weak_from_this()] {
				if (const auto self = scheduler.lock()) {
					self->wakeUp();
				}
			};
			return g_dispatcher().scheduleEvent(delay, wakeUpScheduler, m_rules.context, lane);
		},
		DispatcherLane::Maintenance,
		DispatcherLane::WorldCommit
	);
	return m_wakeUpId != 0;
}
