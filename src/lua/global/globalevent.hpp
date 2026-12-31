/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "lua/global/global_event_scheduler.hpp"
#include "lua/lua_definitions.hpp"
#include "lua/scripts/script_function.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <memory>
	#include <string>
	#include <string_view>
	#include <utility>
#endif

struct LightInfo;

enum LightState_t : uint8_t;

/// One kind of global event.
struct GlobalEventKind {
	GlobalEvent_t type;
	std::string_view word; ///< For the method type() of the scripts, in lower case. The method time() gives the kind without a word.
	std::string_view callbackName; ///< The method that receives the function. The tests compare it with the methods for Lua.
};

inline constexpr std::array globalEventKinds {
	GlobalEventKind { GLOBALEVENT_TIMER, "", "onTime" },
	GlobalEventKind { GLOBALEVENT_STARTUP, "startup", "onStartup" },
	GlobalEventKind { GLOBALEVENT_SHUTDOWN, "shutdown", "onShutdown" },
	GlobalEventKind { GLOBALEVENT_RECORD, "record", "onRecord" },
	GlobalEventKind { GLOBALEVENT_PERIODCHANGE, "periodchange", "onPeriodChange" },
	GlobalEventKind { GLOBALEVENT_ON_THINK, "onthink", "onThink" },
	GlobalEventKind { GLOBALEVENT_SAVE, "save", "onSave" },
};

/// The kind that a script names, in upper or lower case. An unknown word is GLOBALEVENT_NONE.
[[nodiscard]] GlobalEvent_t getGlobalEventType(std::string_view word);

/**
 * One event that a script registers with a name and that belongs to no creature. An event without a kind runs with an interval.
 */
class GlobalEvent final {
public:
	GlobalEvent() = default;

	[[nodiscard]] GlobalEvent_t getEventType() const {
		return m_type;
	}
	void setEventType(GlobalEvent_t type) {
		m_type = type;
	}

	[[nodiscard]] const std::string &getName() const {
		return m_name;
	}
	/// Only before the registration, because the name is the key of the event.
	void setName(std::string eventName) {
		m_name = std::move(eventName);
	}

	[[nodiscard]] uint32_t getInterval() const {
		return m_interval;
	}
	/// The new bits join the ones that are there, so a second call does not replace the first one.
	void addIntervalBits(uint32_t bits) {
		m_interval |= bits;
	}

	/// In milliseconds for an event with an interval and in seconds for one with a time, since the epoch.
	[[nodiscard]] int64_t getNextExecution() const {
		return m_nextExecution;
	}
	void setNextExecution(int64_t time) {
		m_nextExecution = time;
	}

	/// Takes the function on the top of the Lua stack.
	bool bindFunction();
	[[nodiscard]] bool hasFunction() const {
		return m_function.isBound();
	}

	bool executePeriodChange(LightState_t lightState, LightInfo lightInfo) const;
	bool executeRecord(uint32_t current, uint32_t old) const;
	/// For all the other kinds.
	bool executeEvent() const;

private:
	std::string m_name;
	int64_t m_nextExecution = 0;
	ScriptFunction m_function;
	uint32_t m_interval = 0;
	GlobalEvent_t m_type = GLOBALEVENT_NONE;
};

/**
 * All the global events of the server: the scheduler of the intervals, the scheduler of the times of the day, and the events that wait for
 * an occasion of the server. The same name can be once in each of the three.
 */
class GlobalEvents final {
public:
	GlobalEvents() = default;

	// non-copyable
	GlobalEvents(const GlobalEvents &) = delete;
	GlobalEvents &operator=(const GlobalEvents &) = delete;

	static GlobalEvents &getInstance();

	void startup() const;
	void shutdown() const;
	void save() const;

	/// A copy, so the caller can run the events of an occasion that has its own arguments while the scripts register or clear others.
	[[nodiscard]] GlobalEventMap getEventMap(GlobalEvent_t type) const;

	/// The kind that the event has now decides where it stays. Returns false when the name is already there.
	bool registerLuaEvent(const std::shared_ptr<GlobalEvent> &globalEvent);
	void clear();

private:
	/// Runs the events of a kind that has no arguments. A script can register and clear events while it runs.
	void runOccasion(GlobalEvent_t type) const;
	/// Nothing for the kinds that wait for an occasion.
	[[nodiscard]] GlobalEventScheduler* findScheduler(GlobalEvent_t type) const;

	std::shared_ptr<GlobalEventScheduler> m_thinkScheduler = std::make_shared<GlobalEventScheduler>(GlobalEventScheduler::thinkRules);
	std::shared_ptr<GlobalEventScheduler> m_timerScheduler = std::make_shared<GlobalEventScheduler>(GlobalEventScheduler::timerRules);
	GlobalEventMap m_occasionEvents;
};

constexpr auto g_globalEvents = GlobalEvents::getInstance;
