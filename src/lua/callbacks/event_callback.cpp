/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/callbacks/event_callback.hpp"

#include "creatures/creatures_definitions.hpp"
#include "items/item.hpp"
#include "lua/scripts/scripts.hpp"

namespace {
	void setPart(lua_State* L, const char* name, CombatType_t type, int32_t value) {
		lua_createtable(L, 0, 2);
		Lua::setField(L, "value", value);
		Lua::setField(L, "type", type);
		lua_setfield(L, -2, name);
	}

	template <typename T>
	void readField(lua_State* L, const char* name, T &value) {
		lua_getfield(L, -1, name);
		if constexpr (std::is_same_v<T, bool>) {
			if (lua_isboolean(L, -1)) {
				value = Lua::getBoolean(L, -1);
			}
		} else if (lua_isnumber(L, -1)) {
			value = Lua::getNumber<T>(L, -1);
		}
		lua_pop(L, 1);
	}

	void readPart(lua_State* L, const char* name, CombatType_t &type, int32_t &value) {
		lua_getfield(L, -1, name);
		if (lua_istable(L, -1)) {
			readField(L, "value", value);
			readField(L, "type", type);
		}
		lua_pop(L, 1);
	}
}

EventCallback::DamageTable::DamageTable(CombatDamage &damage) :
	m_damage(damage),
	m_reference(create(damage)) { }

int EventCallback::DamageTable::create(const CombatDamage &damage) {
	auto* L = g_scripts().getScriptInterface().getLuaState();
	lua_createtable(L, 0, 5);
	setPart(L, "primary", damage.primary.type, damage.primary.value);
	setPart(L, "secondary", damage.secondary.type, damage.secondary.value);
	Lua::setField(L, "origin", damage.origin);
	lua_pushboolean(L, damage.critical);
	lua_setfield(L, -2, "critical");
	Lua::setField(L, "lifeLeech", damage.lifeLeech);
	return luaL_ref(L, LUA_REGISTRYINDEX);
}

EventCallback::DamageTable::~DamageTable() {
	auto* L = g_scripts().getScriptInterface().getLuaState();
	push(L);
	readPart(L, "primary", m_damage.primary.type, m_damage.primary.value);
	readPart(L, "secondary", m_damage.secondary.type, m_damage.secondary.value);
	readField(L, "origin", m_damage.origin);
	readField(L, "critical", m_damage.critical);
	readField(L, "lifeLeech", m_damage.lifeLeech);
	lua_pop(L, 1);
	luaL_unref(L, LUA_REGISTRYINDEX, m_reference);
}

void EventCallback::DamageTable::push(lua_State* L) const {
	lua_rawgeti(L, LUA_REGISTRYINDEX, m_reference);
}

void EventCallback::ItemOrNil::push(lua_State* L) const {
	if (item) {
		Lua::pushUserdata<Item>(L, item);
		Lua::setItemMetatable(L, -1, item);
	} else {
		lua_pushnil(L);
	}
}

bool EventCallback::canExecute() const {
	if (!hasFunction()) {
		g_logger().warn("[EventCallback::canExecute] Invalid script id for '{}'", m_name);
		return false;
	}
	return true;
}

std::string EventCallback::describe() {
	return "[EventCallback::execute] ";
}

ReturnValue EventCallback::readReason(lua_State* L) {
	auto reason = RETURNVALUE_NOTPOSSIBLE;
	if (lua_isnumber(L, -1)) {
		// A negative number is not a reason, and it must not become RETURNVALUE_NOERROR.
		if (const auto number = lua_tonumber(L, -1); number >= 0) {
			setNumber(reason, number);
		}
	} else if (Lua::getBoolean(L, -1)) {
		reason = RETURNVALUE_NOERROR;
	}
	return reason;
}
