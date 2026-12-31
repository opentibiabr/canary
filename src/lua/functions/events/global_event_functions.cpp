/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/events/global_event_functions.hpp"

#include "lib/logging/logger.hpp"
#include "lua/global/globalevent.hpp"
#include "utils/tools.hpp"
#include "lua/functions/lua_functions_loader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <chrono>
	#include <ctime>
	#include <optional>
#endif

namespace {
	/// The next time that the local clock shows this time of the day, in seconds since the epoch. The current second also counts.
	[[nodiscard]] std::optional<int64_t> getNextMoment(const std::chrono::hh_mm_ss<std::chrono::seconds> &timeOfDay) {
		const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
		std::tm local {};
#if defined(_WIN32) || defined(_WIN64)
		const bool isConverted = localtime_s(&local, &now) == 0;
#else
		const bool isConverted = localtime_r(&now, &local) != nullptr;
#endif
		if (!isConverted) {
			return std::nullopt;
		}

		// It keeps the daylight saving of now, also when the clock changes before that moment.
		local.tm_hour = static_cast<int>(timeOfDay.hours().count());
		local.tm_min = static_cast<int>(timeOfDay.minutes().count());
		local.tm_sec = static_cast<int>(timeOfDay.seconds().count());
		const int64_t today = std::mktime(&local);
		if (today == -1) {
			return std::nullopt;
		}
		return today < now ? today + 24 * 60 * 60 : today;
	}
}

void GlobalEventFunctions::init(lua_State* L) {
	Lua::registerSharedClass<GlobalEvent>(L, "", GlobalEventFunctions::luaCreateGlobalEvent);
	Lua::registerMethod(L, "GlobalEvent", "type", GlobalEventFunctions::luaGlobalEventType);
	Lua::registerMethod(L, "GlobalEvent", "register", GlobalEventFunctions::luaGlobalEventRegister);
	Lua::registerMethod(L, "GlobalEvent", "time", GlobalEventFunctions::luaGlobalEventTime);
	Lua::registerMethod(L, "GlobalEvent", "interval", GlobalEventFunctions::luaGlobalEventInterval);
	/***
	 * @function GlobalEvent:onThink
	 * @param callback fun(interval: integer): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onThink", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onTime
	 * @param callback fun(interval: integer): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onTime", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onStartup
	 * @param callback fun(): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onStartup", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onShutdown
	 * @param callback fun(): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onShutdown", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onRecord
	 * @param callback fun(current: integer, old: integer): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onRecord", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onPeriodChange
	 * @param callback fun(lightState: integer, lightLevel: integer): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onPeriodChange", GlobalEventFunctions::luaGlobalEventOnCallback);
	/***
	 * @function GlobalEvent:onSave
	 * @param callback fun(): boolean
	 * @return boolean
	 */
	Lua::registerMethod(L, "GlobalEvent", "onSave", GlobalEventFunctions::luaGlobalEventOnCallback);
}

/***
 * @class GlobalEvent
 * @overload fun(name: string): GlobalEvent
 */
int GlobalEventFunctions::luaCreateGlobalEvent(lua_State* L) {
	// GlobalEvent(name)
	const auto event = std::make_shared<GlobalEvent>();
	event->setName(Lua::getString(L, 2));
	Lua::pushSharedUserdata<GlobalEvent>(L, event);
	return 1;
}

int GlobalEventFunctions::luaGlobalEventType(lua_State* L) {
	// globalevent:type(callback)
	const auto event = Lua::getUserdataShared<GlobalEvent>(L, 1, "GlobalEvent");
	if (!event) {
		lua_pushnil(L);
		return 1;
	}

	const std::string word = Lua::getString(L, 2);
	const auto type = getGlobalEventType(word);
	if (type == GLOBALEVENT_NONE) {
		g_logger().error("[GlobalEventFunctions::luaGlobalEventType] - Invalid type for global event: {}", word);
		Lua::pushBoolean(L, false);
		return 1;
	}

	event->setEventType(type);
	Lua::pushBoolean(L, true);
	return 1;
}

int GlobalEventFunctions::luaGlobalEventRegister(lua_State* L) {
	// globalevent:register()
	const auto event = Lua::getUserdataShared<GlobalEvent>(L, 1, "GlobalEvent");
	if (!event) {
		lua_pushnil(L);
		return 1;
	}

	if (!event->hasFunction()) {
		Lua::pushBoolean(L, false);
		return 1;
	}

	if (event->getEventType() == GLOBALEVENT_NONE && event->getInterval() == 0) {
		g_logger().error("{} - No interval for globalevent with name {}", __FUNCTION__, event->getName());
		Lua::pushBoolean(L, false);
		return 1;
	}

	Lua::pushBoolean(L, g_globalEvents().registerLuaEvent(event));
	return 1;
}

int GlobalEventFunctions::luaGlobalEventOnCallback(lua_State* L) {
	// globalevent:onThink(callback), and the same for the other kinds
	const auto event = Lua::getUserdataShared<GlobalEvent>(L, 1, "GlobalEvent");
	if (!event) {
		lua_pushnil(L);
		return 1;
	}

	Lua::pushBoolean(L, event->bindFunction());
	return 1;
}

int GlobalEventFunctions::luaGlobalEventTime(lua_State* L) {
	// globalevent:time(time)
	const auto event = Lua::getUserdataShared<GlobalEvent>(L, 1, "GlobalEvent");
	if (!event) {
		lua_pushnil(L);
		return 1;
	}

	const std::string timeText = Lua::getString(L, 2);
	const auto timeOfDay = parseTimeOfDay(timeText);
	const auto nextExecution = timeOfDay ? getNextMoment(*timeOfDay) : std::nullopt;
	if (!nextExecution) {
		g_logger().error("[GlobalEventFunctions::luaGlobalEventTime] - Invalid time {} for globalevent with name: {}", timeText, event->getName());
		Lua::pushBoolean(L, false);
		return 1;
	}

	// The scripts receive the interval of the event, and in an event with a time it has the hour in the high bits.
	event->addIntervalBits(static_cast<uint32_t>(timeOfDay->hours().count()) << 16);
	event->setNextExecution(*nextExecution);
	event->setEventType(GLOBALEVENT_TIMER);
	Lua::pushBoolean(L, true);
	return 1;
}

int GlobalEventFunctions::luaGlobalEventInterval(lua_State* L) {
	// globalevent:interval(interval)
	const auto event = Lua::getUserdataShared<GlobalEvent>(L, 1, "GlobalEvent");
	if (!event) {
		lua_pushnil(L);
		return 1;
	}

	const auto interval = Lua::getNumber<uint32_t>(L, 2);
	event->addIntervalBits(interval);
	event->setNextExecution(OTSYS_TIME() + interval);
	Lua::pushBoolean(L, true);
	return 1;
}
