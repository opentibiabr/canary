/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/creatures/player/group_functions.hpp"

#include "creatures/players/grouping/groups.hpp"
#include "game/game.hpp"
#include "lua/functions/lua_functions_loader.hpp"

void GroupFunctions::init(lua_State* L) {
	Lua::registerSharedClass<Group>(L, "", GroupFunctions::luaGroupCreate);
	Lua::registerMetaMethod(L, "Group", "__eq", Lua::luaUserdataCompare);

	Lua::registerMethod(L, "Group", "getId", GroupFunctions::luaGroupGetId);
	Lua::registerMethod(L, "Group", "getName", GroupFunctions::luaGroupGetName);
	Lua::registerMethod(L, "Group", "getFlags", GroupFunctions::luaGroupGetFlags);
	Lua::registerMethod(L, "Group", "getAccess", GroupFunctions::luaGroupGetAccess);
	Lua::registerMethod(L, "Group", "getMaxDepotItems", GroupFunctions::luaGroupGetMaxDepotItems);
	Lua::registerMethod(L, "Group", "getMaxVipEntries", GroupFunctions::luaGroupGetMaxVipEntries);
	Lua::registerMethod(L, "Group", "hasFlag", GroupFunctions::luaGroupHasFlag);
}

int GroupFunctions::luaGroupCreate(lua_State* L) {
	// Group(id)
	const uint32_t id = Lua::getNumber<uint32_t>(L, 2);

	const auto &group = g_game().groups.getGroup(id);
	if (group) {
		Lua::pushSharedUserdata<Group>(L, group);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetId(lua_State* L) {
	// group:getId()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		lua_pushnumber(L, group->id);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetName(lua_State* L) {
	// group:getName()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		Lua::pushString(L, group->name);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetFlags(lua_State* L) {
	// group:getFlags()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		std::bitset<magic_enum::enum_integer(PlayerFlags_t::FlagLast)> flags;
		for (uint8_t i = 0; i < magic_enum::enum_integer(PlayerFlags_t::FlagLast); ++i) {
			if (group->flags[i]) {
				flags.set(i);
			}
		}
		lua_pushnumber(L, static_cast<lua_Number>(flags.to_ullong()));
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetAccess(lua_State* L) {
	// group:getAccess()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		Lua::pushBoolean(L, group->access);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetMaxDepotItems(lua_State* L) {
	// group:getMaxDepotItems()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		lua_pushnumber(L, group->maxDepotItems);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

int GroupFunctions::luaGroupGetMaxVipEntries(lua_State* L) {
	// group:getMaxVipEntries()
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		lua_pushnumber(L, group->maxVipEntries);
	} else {
		lua_pushnil(L);
	}
	return 1;
}

PlayerFlags_t GroupFunctions::getPlayerFlag(lua_State* L, int32_t arg) {
	// The flag has 8 bits, so a bigger number has to be refused before it becomes one.
	const auto number = Lua::getNumber<int64_t>(L, arg);
	const bool exists = number >= 0 && number < Groups::getFlagNumber(PlayerFlags_t::FlagLast);
	return exists ? static_cast<PlayerFlags_t>(number) : PlayerFlags_t::FlagLast;
}

int GroupFunctions::luaGroupHasFlag(lua_State* L) {
	// group:hasFlag(flag)
	const auto &group = Lua::getUserdataShared<Group>(L, 1, "Group");
	if (group) {
		const auto flag = Groups::getFlagNumber(getPlayerFlag(L, 2));
		Lua::pushBoolean(L, flag < group->flags.size() && group->flags[flag]);
	} else {
		lua_pushnil(L);
	}
	return 1;
}
