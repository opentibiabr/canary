/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/scripts/script_function.hpp"

#include "creatures/monsters/monster.hpp"
#include "creatures/npcs/npc.hpp"
#include "creatures/players/grouping/party.hpp"
#include "creatures/players/player.hpp"
#include "game/zones/zone.hpp"
#include "items/containers/container.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lib/logging/logger.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/scripts.hpp"

namespace {
	LuaScriptInterface &getInterface() {
		return g_scripts().getScriptInterface();
	}

	template <typename T>
	void pushOrNil(lua_State* L, const std::shared_ptr<T> &object) {
		if (object) {
			Lua::pushSharedUserdata<T>(L, object);
		} else {
			lua_pushnil(L);
		}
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

bool ScriptFunction::runForResults(lua_State* L, int parameters, int results, Latency latency) {
	if (latency == Latency::Measured) {
		return getInterface().callFunctionForResults(parameters, results);
	}

	// Not through the interface, which measures the latency of each call: these events run on every hit.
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
	pushOrNil(L, player);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Monster> &monster) {
	pushOrNil(L, monster);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Npc> &npc) {
	pushOrNil(L, npc);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Creature> &creature) {
	if (creature) {
		Lua::pushUserdata<Creature>(L, creature);
		Lua::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Party> &party) {
	pushOrNil(L, party);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Container> &container) {
	pushOrNil(L, container);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Tile> &tile) {
	pushOrNil(L, tile);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Zone> &zone) {
	pushOrNil(L, zone);
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Thing> &thing) {
	if (thing) {
		Lua::pushThing(L, thing);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Cylinder> &cylinder) {
	if (cylinder) {
		Lua::pushCylinder(L, cylinder);
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const ItemType* itemType) {
	if (itemType) {
		Lua::pushUserdata<const ItemType>(L, itemType);
		Lua::setMetatable(L, -1, "ItemType");
	} else {
		lua_pushnil(L);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const std::shared_ptr<Item> &item) {
	if (item) {
		// The type is already known, so this does not ask the object for it like pushThing() does.
		Lua::pushUserdata<Item>(L, item);
		Lua::setItemMetatable(L, -1, item);
	} else {
		Lua::pushThing(L, nullptr);
	}
}

void ScriptFunction::pushArgument(lua_State* L, const CombatDamage &damage) {
	Lua::pushCombatDamage(L, damage);
}

void ScriptFunction::pushArgument(lua_State* L, const Position &position) {
	Lua::pushPosition(L, position);
}

void ScriptFunction::pushArgument(lua_State* L, const Outfit_t &outfit) {
	Lua::pushOutfit(L, outfit);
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
