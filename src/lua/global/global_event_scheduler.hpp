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
	#include <map>
	#include <memory>
	#include <string>
	#include <string_view>
#endif

class GlobalEvent;

/// Every pass and every question use this order, which is the order of the names.
using GlobalEventMap = std::map<std::string, std::shared_ptr<GlobalEvent>, std::less<>>;

/**
 * The global events that run when their moment comes, and the only pending wake-up for all of them.
 *
 * Each wake-up visits the events by name, runs the ones that are due and asks for the next wake-up when the first of the others is due.
 * There is never more than one pending wake-up, not even when a script registers or clears events while it runs.
 *
 * It must be owned by a shared pointer: the pending wake-up keeps a weak reference and does nothing after the scheduler is gone.
 */
class GlobalEventScheduler final : public std::enable_shared_from_this<GlobalEventScheduler> {
public:
	/// What is different between the two schedulers. The clock decides the unit of all the moments and waits.
	struct Rules {
		std::string_view name; ///< For the log.
		std::string_view context; ///< For the dispatcher and the log.
		int64_t (*getNow)();
		int64_t (*getPeriod)(const GlobalEvent &event); ///< From one run to the next one.
		uint32_t (*toDelay)(int64_t wait); ///< To the milliseconds of the dispatcher.
		bool (*run)(const GlobalEvent &event); ///< Returns whether the event stays in the scheduler.
	};

	/// For onThink: milliseconds, and the period is the interval of the event.
	static const Rules thinkRules;
	/// For onTime: seconds, once per day. An event that answers false leaves the scheduler.
	static const Rules timerRules;

	explicit GlobalEventScheduler(const Rules &rules) :
		m_rules(rules) { }

	// non-copyable
	GlobalEventScheduler(const GlobalEventScheduler &) = delete;
	GlobalEventScheduler &operator=(const GlobalEventScheduler &) = delete;

	/// Returns false when the name is already there, or when the dispatcher refuses the first wake-up. Then the event is not kept.
	bool add(const std::shared_ptr<GlobalEvent> &event);
	/// Removes all the events and cancels the wake-up.
	void clear();

	[[nodiscard]] const GlobalEventMap &getEvents() const {
		return m_events;
	}

private:
	void wakeUp();
	bool schedule(uint32_t delay);

	Rules m_rules;
	GlobalEventMap m_events;
	uint64_t m_wakeUpId = 0; ///< In the dispatcher. It is 0 when nothing is pending, also while the events run.
	uint32_t m_clearCount = 0; ///< Shows to a pass that a script cleared the events that it was visiting.
};
