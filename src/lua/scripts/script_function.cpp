/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/scripts/script_function.hpp"

#include "creatures/npcs/npc.hpp"
#include "creatures/players/player.hpp"
#include "items/item.hpp"
#include "lib/logging/logger.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/scripts.hpp"

namespace {
	LuaScriptInterface &getInterface() {
		return g_scripts().getScriptInterface();
	}
}

bool ScriptFunction::bindFromStack(std::string_view owner) {
	auto &scripts = getInterface();
	const int32_t id = scripts.getEvent();
	if (id == -1) {
		reset();
		g_logger().error("[{}::bindFunction] Failed to load event. Script name: '{}', Module: '{}'", owner, scripts.getLoadingScriptName(), scripts.getInterfaceName());
		return false;
	}

	m_id = id;
	return true;
}

std::string ScriptFunction::getFile() const {
	return getInterface().getFileById(m_id);
}

lua_State* ScriptFunction::begin() const {
	if (!Lua::reserveScriptEnv()) {
		return nullptr;
	}

	auto &scripts = getInterface();
	Lua::getScriptEnv()->setScriptId(m_id, &scripts);
	// Without a function this pushes nil. The call then fails and is reported like any other error of a script.
	scripts.pushFunction(m_id);
	return scripts.getLuaState();
}

void ScriptFunction::reportOverflow(const std::string &caller) {
	g_logger().error("{}Call stack overflow. Too many lua script calls being nested.", caller);
}

bool ScriptFunction::finishWithAnswer(int parameters) {
	return getInterface().callFunction(parameters);
}

void ScriptFunction::finish(int parameters) {
	getInterface().callVoidFunction(parameters);
}

bool ScriptFunction::runForResults(lua_State* L, int parameters, int results) {
	// Not through the interface, which measures the latency of each call: this form runs on every hit.
	if (Lua::protectedCall(L, parameters, results) == 0) {
		return true;
	}

	Lua::reportError(nullptr, Lua::popString(L));
	Lua::resetScriptEnv();
	return false;
}

void ScriptFunction::releaseResults(lua_State* L, int results) {
	lua_pop(L, results);
	Lua::resetScriptEnv();
}

int ScriptFunction::countValues(lua_State* L) {
	return lua_gettop(L);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Player> &player) {
	if (player) {
		Lua::pushSharedUserdata<Player>(L, player);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Npc> &npc) {
	if (npc) {
		Lua::pushSharedUserdata<Npc>(L, npc);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Creature> &creature) {
	if (creature) {
		Lua::pushUserdata<Creature>(L, creature);
		Lua::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Item> &item) {
	Lua::pushThing(L, item);
}

void ScriptFunction::pushArgument(lua_State* L, const CombatDamage &damage) {
	Lua::pushCombatDamage(L, damage);
}

void ScriptFunction::pushArgument(lua_State* L, const Position &position) {
	Lua::pushPosition(L, position);
}

void ScriptFunction::pushArgument(lua_State* L, const std::string &text) {
	Lua::pushString(L, text);
}

void ScriptFunction::pushNumber(lua_State* L, double number) {
	lua_pushnumber(L, number);
}

void ScriptFunction::pushBoolean(lua_State* L, bool value) {
	Lua::pushBoolean(L, value);
}
