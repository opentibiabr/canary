/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/events/event_callback_functions.hpp"

#include "lua/callbacks/event_callback.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "utils/tools.hpp"
#include "items/item.hpp"
#include "creatures/players/player.hpp"
#include "lua/functions/lua_functions_loader.hpp"

/**
 * @class EventCallbackFunctions
 * @brief Class providing Lua functions for manipulating event callbacks.
 *
 * @note This class is derived from LuaScriptInterface and defines several static functions that are exposed to the Lua environment.
 * @details It allows Lua scripts to create, configure, and register event callbacks.
 *
 * @see LuaScriptInterface
 */

void EventCallbackFunctions::init(lua_State* luaState) {
	Lua::registerSharedClass<EventCallback>(luaState, "", EventCallbackFunctions::luaEventCallbackCreate);
	Lua::registerMethod(luaState, "EventCallback", "type", EventCallbackFunctions::luaEventCallbackType);
	Lua::registerMethod(luaState, "EventCallback", "priority", EventCallbackFunctions::luaEventCallbackPriority);
	Lua::registerMethod(luaState, "EventCallback", "register", EventCallbackFunctions::luaEventCallbackRegister);
}

int EventCallbackFunctions::luaEventCallbackCreate(lua_State* luaState) {
	const auto &callbackName = Lua::getString(luaState, 2);
	if (callbackName.empty()) {
		Lua::reportErrorFunc("Invalid callback name");
		return 0;
	}

	bool skipDuplicationCheck = Lua::getBoolean(luaState, 3, false);
	const auto eventCallback = std::make_shared<EventCallback>(callbackName, skipDuplicationCheck);
	Lua::pushSharedUserdata<EventCallback>(luaState, eventCallback);
	return 1;
}

int EventCallbackFunctions::luaEventCallbackType(lua_State* luaState) {
	const auto &callback = Lua::getUserdataShared<EventCallback>(luaState, 1, "EventCallback");
	if (!callback) {
		Lua::reportErrorFunc("EventCallback is nil");
		return 0;
	}

	auto typeName = Lua::getString(luaState, 2);
	auto lowerTypeName = asLowerCaseString(typeName);
	bool found = false;
	for (auto enumValue : magic_enum::enum_values<EventCallback_t>()) {
		std::string enumName = std::string(magic_enum::enum_name(enumValue));
		auto lowerEnumTypeName = asLowerCaseString(enumName);

		if (lowerEnumTypeName == lowerTypeName) {
			callback->setType(enumValue);
			callback->setScriptTypeName(typeName);
			found = true;
			break;
		}
	}

	if (!found) {
		g_logger().error("[{}] No valid event name: {}", __func__, typeName);
		Lua::pushBoolean(luaState, false);
		return 1;
	}

	Lua::pushBoolean(luaState, true);
	return 1;
}

/***
 * Sets the priority. Without a value, returns the current one.
 * @function EventCallback:priority
 * @param value number
 * @return boolean
 * @overload fun(self: EventCallback): number
 */
int EventCallbackFunctions::luaEventCallbackPriority(lua_State* luaState) {
	const auto &callback = Lua::getUserdataShared<EventCallback>(luaState, 1, "EventCallback");
	if (!callback) {
		Lua::reportErrorFunc("EventCallback is nil");
		return 0;
	}

	if (lua_gettop(luaState) == 1) {
		lua_pushnumber(luaState, callback->getPriority());
		return 1;
	}

	callback->setPriority(Lua::getNumber<int32_t>(luaState, 2));
	Lua::pushBoolean(luaState, true);
	return 1;
}

int EventCallbackFunctions::luaEventCallbackRegister(lua_State* luaState) {
	const auto &callback = Lua::getUserdataShared<EventCallback>(luaState, 1, "EventCallback");
	if (!callback) {
		return 0;
	}

	if (!callback->isLoadedScriptId()) {
		return 0;
	}

	if (g_callbacks().isCallbackRegistered(callback)) {
		Lua::reportErrorFunc(fmt::format("EventCallback is duplicated for event with name: {}", callback->getName()));
		return 0;
	}

	g_callbacks().addCallback(callback);
	Lua::pushBoolean(luaState, true);
	return 1;
}

// Callback functions
int EventCallbackFunctions::luaEventCallbackLoad(lua_State* luaState) {
	const auto &callback = Lua::getUserdataShared<EventCallback>(luaState, 1, "EventCallback");
	if (!callback) {
		return 0;
	}

	if (!callback->loadScriptId()) {
		Lua::reportErrorFunc("Cannot load callback");
		return 0;
	}

	Lua::pushBoolean(luaState, true);
	return 1;
}
