/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "declarations.hpp"
#include "lua/scripts/luajit_sync.hpp"
#include "game/movement/position.hpp"
#include "lua/scripts/script_environment.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <string_view>
	#include <type_traits>
#endif

class Combat;
class Condition;
class Container;
class Creature;
class Cylinder;
class Game;
class InstantSpell;
class Item;
class Monster;
class Npc;
class Party;
class Player;
class Thing;
class Tile;
class Guild;
class Zone;
class KV;
class NetworkMessage;
class Action;
class TalkAction;
class CreatureEvent;
class GlobalEvent;
class EventCallback;
class Town;
class Vocation;
class Shop;
class Loot;
class MonsterSpell;
class MonsterType;
class Weapon;
class Spell;
class Charm;
class BatchUpdate;
struct ModalWindow;
struct Group;
struct Mount;

using lua_Number = double;

struct LuaVariant;

template <typename T>
struct LuaUserdataTraits;

template <>
struct LuaUserdataTraits<KV> {
	static constexpr std::string_view name = "KV";
};

template <>
struct LuaUserdataTraits<NetworkMessage> {
	static constexpr std::string_view name = "NetworkMessage";
};

template <>
struct LuaUserdataTraits<Condition> {
	static constexpr std::string_view name = "Condition";
};

template <>
struct LuaUserdataTraits<Action> {
	static constexpr std::string_view name = "Action";
};

template <>
struct LuaUserdataTraits<BatchUpdate> {
	static constexpr std::string_view name = "BatchUpdate";
};

template <>
struct LuaUserdataTraits<Charm> {
	static constexpr std::string_view name = "Charm";
};

template <>
struct LuaUserdataTraits<Combat> {
	static constexpr std::string_view name = "Combat";
};

template <>
struct LuaUserdataTraits<CreatureEvent> {
	static constexpr std::string_view name = "CreatureEvent";
};

template <>
struct LuaUserdataTraits<EventCallback> {
	static constexpr std::string_view name = "EventCallback";
};

template <>
struct LuaUserdataTraits<GlobalEvent> {
	static constexpr std::string_view name = "GlobalEvent";
};

template <>
struct LuaUserdataTraits<Group> {
	static constexpr std::string_view name = "Group";
};

template <>
struct LuaUserdataTraits<Guild> {
	static constexpr std::string_view name = "Guild";
};

template <>
struct LuaUserdataTraits<Loot> {
	static constexpr std::string_view name = "Loot";
};

template <>
struct LuaUserdataTraits<ModalWindow> {
	static constexpr std::string_view name = "ModalWindow";
};

template <>
struct LuaUserdataTraits<MonsterSpell> {
	static constexpr std::string_view name = "MonsterSpell";
};

template <>
struct LuaUserdataTraits<MonsterType> {
	static constexpr std::string_view name = "MonsterType";
};

template <>
struct LuaUserdataTraits<Mount> {
	static constexpr std::string_view name = "Mount";
};

// Only to push a container, a monster, an NPC, a party, a player or a tile. These classes register their own finalizer. Scripts also receive
// most of them through their base types.
template <>
struct LuaUserdataTraits<Container> {
	static constexpr std::string_view name = "Container";
};

template <>
struct LuaUserdataTraits<Monster> {
	static constexpr std::string_view name = "Monster";
};

template <>
struct LuaUserdataTraits<Npc> {
	static constexpr std::string_view name = "Npc";
};

template <>
struct LuaUserdataTraits<Party> {
	static constexpr std::string_view name = "Party";
};

template <>
struct LuaUserdataTraits<Player> {
	static constexpr std::string_view name = "Player";
};

template <>
struct LuaUserdataTraits<Tile> {
	static constexpr std::string_view name = "Tile";
};

template <>
struct LuaUserdataTraits<Shop> {
	static constexpr std::string_view name = "Shop";
};

template <>
struct LuaUserdataTraits<Spell> {
	static constexpr std::string_view name = "Spell";
};

template <>
struct LuaUserdataTraits<TalkAction> {
	static constexpr std::string_view name = "TalkAction";
};

template <>
struct LuaUserdataTraits<Town> {
	static constexpr std::string_view name = "Town";
};

template <>
struct LuaUserdataTraits<Vocation> {
	static constexpr std::string_view name = "Vocation";
};

template <>
struct LuaUserdataTraits<Weapon> {
	static constexpr std::string_view name = "Weapon";
};

template <>
struct LuaUserdataTraits<Zone> {
	static constexpr std::string_view name = "Zone";
};

#define reportErrorFunc(a) reportError(__FUNCTION__, a, true)

class Lua {
public:
	static void load(lua_State* L);
	static void closeShellAccess(lua_State* L);

	static std::string getErrorDesc(ErrorCode_t code);

	static void reportError(const char* function, const std::string &error_desc, bool stack_trace = false);
	static int luaErrorHandler(lua_State* L);

	static void pushThing(lua_State* L, const std::shared_ptr<Thing> &thing);
	static void pushVariant(lua_State* L, const LuaVariant &var);
	static void pushString(lua_State* L, const std::string &value);
	static void pushNumber(lua_State* L, lua_Number value);
	static void pushCallback(lua_State* L, int32_t callback);
	static void pushCylinder(lua_State* L, const std::shared_ptr<Cylinder> &cylinder);

	static std::string popString(lua_State* L);
	static int32_t popCallback(lua_State* L);

	template <class T>
	static void pushUserdata(lua_State* L, T* value) {
		T** userdata = static_cast<T**>(lua_newuserdata(L, sizeof(T*)));
		*userdata = value;
	}

	static void setMetatable(lua_State* L, int32_t index, const std::string &name);
	static void setWeakMetatable(lua_State* L, int32_t index, const std::string &name);
	static void setItemMetatable(lua_State* L, int32_t index, const std::shared_ptr<Item> &item);
	static void setCreatureMetatable(lua_State* L, int32_t index, const std::shared_ptr<Creature> &creature);

	template <typename T>
	static T getNumber(lua_State* L, int32_t arg, std::source_location location = std::source_location::current()) {
		auto number = lua_tonumber(L, arg);

		if constexpr (std::is_enum_v<T>) {
			return static_cast<T>(static_cast<int64_t>(number));
		}

		if constexpr (std::is_integral_v<T>) {
			if constexpr (std::is_unsigned_v<T>) {
				if (number < 0) {
					g_logger().debug("[{}] overflow, setting to default unsigned value (0), called line: {}:{}, in {}", __FUNCTION__, location.line(), location.column(), location.function_name());
					return T(0);
				}
			}
			return static_cast<T>(number);
		}
		if constexpr (std::is_floating_point_v<T>) {
			return static_cast<T>(number);
		}

		return T {};
	}

	template <typename T>
	static T getNumber(lua_State* L, int32_t arg, T defaultValue) {
		const auto parameters = lua_gettop(L);
		if (parameters == 0 || arg > parameters) {
			return defaultValue;
		}
		return getNumber<T>(L, arg);
	}
	template <class T>
	static T* getUserdata(lua_State* L, int32_t arg) {
		T** userdata = getRawUserdata<T>(L, arg);
		if (!userdata) {
			return nullptr;
		}
		return *userdata;
	}
	template <class T>
	static T** getRawUserdata(lua_State* L, int32_t arg) {
		return static_cast<T**>(lua_touserdata(L, arg));
	}

	static bool getBoolean(lua_State* L, int32_t arg) {
		return lua_toboolean(L, arg) != 0;
	}
	static bool getBoolean(lua_State* L, int32_t arg, bool defaultValue) {
		const auto parameters = lua_gettop(L);
		if (parameters == 0 || arg > parameters) {
			return defaultValue;
		}
		return lua_toboolean(L, arg) != 0;
	}

	static std::string getFormatedLoggerMessage(lua_State* L);
	static std::string getString(lua_State* L, int32_t arg);
	static std::string getString(lua_State* L, int32_t arg, std::string defaultValue) {
		const auto parameters = lua_gettop(L);
		if (parameters == 0 || arg > parameters) {
			return defaultValue;
		}
		return getString(L, arg);
	}
	static CombatDamage getCombatDamage(lua_State* L);
	static Position getPosition(lua_State* L, int32_t arg, int32_t &stackpos);
	static Position getPosition(lua_State* L, int32_t arg);
	static Outfit_t getOutfit(lua_State* L, int32_t arg);
	static LuaVariant getVariant(lua_State* L, int32_t arg);

	static std::shared_ptr<Thing> getThing(lua_State* L, int32_t arg);
	static std::shared_ptr<Creature> getCreature(lua_State* L, int32_t arg);
	static std::shared_ptr<Player> getPlayer(lua_State* L, int32_t arg, bool allowOffline = false);
	static std::shared_ptr<Guild> getGuild(lua_State* L, int32_t arg, bool allowOffline = false);

	template <typename T>
	static T getField(lua_State* L, int32_t arg, const std::string &key) {
		lua_getfield(L, arg, key.c_str());
		return getNumber<T>(L, -1);
	}

	static std::string getFieldString(lua_State* L, int32_t arg, const std::string &key);

	static LuaData_t getUserdataType(lua_State* L, int32_t arg);
	static std::string getUserdataTypeName(LuaData_t userType);

	static bool isNumber(lua_State* L, int32_t arg) {
		return lua_type(L, arg) == LUA_TNUMBER;
	}
	static bool isString(lua_State* L, int32_t arg) {
		return lua_isstring(L, arg) != 0;
	}
	static bool isBoolean(lua_State* L, int32_t arg) {
		return lua_isboolean(L, arg);
	}
	static bool isTable(lua_State* L, int32_t arg) {
		return lua_istable(L, arg);
	}
	static bool isFunction(lua_State* L, int32_t arg) {
		return lua_isfunction(L, arg);
	}
	static bool isNil(lua_State* L, int32_t arg) {
		return lua_isnil(L, arg);
	}
	static bool isUserdata(lua_State* L, int32_t arg) {
		return lua_isuserdata(L, arg) != 0;
	}

	static void pushBoolean(lua_State* L, bool value);
	static void pushCombatDamage(lua_State* L, const CombatDamage &damage);
	static void pushFullCombatDamage(lua_State* L, const CombatDamage &damage);
	static void pushInstantSpell(lua_State* L, const InstantSpell &spell);
	static void pushPosition(lua_State* L, const Position &position, int32_t stackpos = 0);
	static void pushOutfit(lua_State* L, const Outfit_t &outfit);

	static void setField(lua_State* L, const char* index, lua_Number value) {
		lua_pushnumber(L, value);
		lua_setfield(L, -2, index);
	}

	static void setField(lua_State* L, const char* index, const std::string &value) {
		pushString(L, value);
		lua_setfield(L, -2, index);
	}

	static std::string escapeString(const std::string &string);

	static int protectedCall(lua_State* L, int nargs, int nresults);

	static ScriptEnvironment* getScriptEnv() {
		if (scriptEnvIndex < 0 || scriptEnvIndex >= 16) {
			g_logger().error("[{}]: scriptEnvIndex out of bounds!", __FUNCTION__);
			return nullptr;
		}

		assert(scriptEnvIndex >= 0 && scriptEnvIndex < 16);
		return scriptEnv + scriptEnvIndex;
	}

	static bool reserveScriptEnv() {
		// The callers do not release an environment that they did not get, so a refusal must not take one
		if (scriptEnvIndex >= 15) {
			return false;
		}
		++scriptEnvIndex;
		return true;
	}

	static void resetScriptEnv() {
		if (scriptEnvIndex < 0) {
			g_logger().error("[{}]: scriptEnvIndex out of bounds!", __FUNCTION__);
			return;
		}

		assert(scriptEnvIndex >= 0);
		scriptEnv[scriptEnvIndex--].resetEnv();
	}

	/**
	 * @brief Checks whether the metatable of the object at the given Lua stack index inherits from a specified metatable.
	 *
	 * This function verifies whether the metatable of the object either exactly matches the expected metatable
	 * or, by traversing its inheritance chain via the "__name" and "baseclass" fields (or via the "__index" table),
	 * determines if it ultimately inherits from a metatable with the expected name.
	 *
	 * @param L The Lua state.
	 * @param index The stack index of the object.
	 * @param expectedName The expected metatable name to check for in the inheritance chain.
	 * @return true if the object's metatable is the expected one or inherits from it; false otherwise.
	 */
	static bool checkMetatableInheritance(lua_State* L, int index, const char* expectedName);

	/**
	 * @brief Retrieves a shared pointer to a userdata object from the Lua stack with inheritance support.
	 *
	 * This function attempts to extract a `std::shared_ptr<T>` from the given Lua stack index.
	 * It ensures that the userdata at the specified index either has the expected metatable directly
	 * or inherits from the expected metatable (by traversing the inheritance chain via the "__name"
	 * and "baseclass" fields) before attempting to retrieve it. This validation prevents crashes
	 * due to invalid or outdated Lua bindings, ensuring that only correctly-typed userdata is accessed.
	 *
	 * @tparam T The C++ class type of the userdata.
	 * @param L The Lua state.
	 * @param arg The index of the Lua stack where the userdata is expected to be.
	 * @param expectedMetatableName The expected metatable name associated with the userdata.
	 *                              This ensures that the retrieved object is of the correct type.
	 *                              The metatable name should match the one assigned when the userdata
	 *                              was originally pushed into Lua, or be found within its inheritance chain.
	 *
	 * @return std::shared_ptr<T> A valid shared pointer to the requested object if the userdata exists
	 *         and either has the correct metatable or inherits from the expected metatable. If the userdata
	 *         is missing or does not satisfy these conditions, returns nullptr.
	 */
	template <class T>
	static std::shared_ptr<T> getUserdataShared(lua_State* L, int32_t arg, const char* expectedMetatableName) {
		auto userdata = static_cast<std::shared_ptr<T>*>(luaL_testudata(L, arg, expectedMetatableName));
		if (!userdata) {
			if (!checkMetatableInheritance(L, arg, expectedMetatableName)) {
				return nullptr;
			}

			userdata = static_cast<std::shared_ptr<T>*>(lua_touserdata(L, arg));
		}
		return userdata ? *userdata : nullptr;
	}

	template <class T>
	static std::shared_ptr<T>* getRawUserDataShared(lua_State* L, int32_t arg) {
		return static_cast<std::shared_ptr<T>*>(lua_touserdata(L, arg));
	}

	template <class T>
	static constexpr std::string_view getUserdataMetatableName() {
		using RawT = std::remove_cv_t<T>;
		static_assert(
			requires { LuaUserdataTraits<RawT>::name; }, "LuaUserdataTraits<T>::name must be defined for shared userdata"
		);
		return LuaUserdataTraits<RawT>::name;
	}

	template <class T>
	static int luaSharedPtrGarbageCollection(lua_State* L) {
		const std::string metatableName(getUserdataMetatableName<T>());
		auto objPtr = static_cast<std::shared_ptr<T>*>(luaL_testudata(L, 1, metatableName.c_str()));
		if (!objPtr) {
			if (!checkMetatableInheritance(L, 1, metatableName.c_str())) {
				return 0;
			}

			objPtr = static_cast<std::shared_ptr<T>*>(lua_touserdata(L, 1));
		}
		if (!objPtr) {
			return 0;
		}

		std::destroy_at(objPtr);
		std::construct_at(objPtr);
		return 0;
	}

	template <class T>
	static void registerSharedClass(lua_State* L, const std::string &baseClass, lua_CFunction newFunction = nullptr) {
		if (!baseClass.empty()) {
			luaL_error(L, "typed shared userdata does not support baseClass inheritance");
			return;
		}

		const std::string className(getUserdataMetatableName<T>());
		registerClass(L, className, baseClass, newFunction);
		registerMetaMethod(L, className, "__gc", luaSharedPtrGarbageCollection<T>);
	}

	template <class T>
	static void pushSharedUserdata(lua_State* L, std::shared_ptr<T> value) {
		static_assert(!std::is_const_v<T>, "pushSharedUserdata<T> requires a non-const shared_ptr type");
		auto userData = static_cast<std::shared_ptr<T>*>(lua_newuserdata(L, sizeof(std::shared_ptr<T>)));
		new (userData) std::shared_ptr<T>(std::move(value));
		setMetatable(L, -1, std::string(getUserdataMetatableName<T>()));
	}

	template <class T>
	static void pushBorrowedSharedUserdata(lua_State* L, T &value) {
		static_assert(!std::is_const_v<T>, "pushBorrowedSharedUserdata<T> requires a non-const borrowed type");
		// This only prevents invalid delete and releases the control block; callers must not keep it past the callback.
		pushSharedUserdata<T>(L, std::shared_ptr<T>(&value, [](T*) { }));
	}

	template <class T>
	[[deprecated("use pushSharedUserdata<T> or pushBorrowedSharedUserdata<T>")]] static void pushUserdata(lua_State* L, std::shared_ptr<T> value) {
		// This is basically malloc from C++ point of view.
		auto userData = static_cast<std::shared_ptr<T>*>(lua_newuserdata(L, sizeof(std::shared_ptr<T>)));
		// Copy constructor, bumps ref count.
		new (userData) std::shared_ptr<T>(value);
	}

	static void registerClass(lua_State* L, const std::string &className, const std::string &baseClass, lua_CFunction newFunction = nullptr);
	[[deprecated("use registerSharedClass<T> with LuaUserdataTraits<T>")]] static void registerSharedClass(lua_State* L, const std::string &className, const std::string &baseClass, lua_CFunction newFunction = nullptr);
	static void registerMethod(lua_State* L, const std::string &globalName, const std::string &methodName, lua_CFunction func);
	static void registerMetaMethod(lua_State* L, const std::string &className, const std::string &methodName, lua_CFunction func);
	static void registerTable(lua_State* L, const std::string &tableName);
	static void registerVariable(lua_State* L, const std::string &tableName, const std::string &name, lua_Number value);

	static void registerGlobalBoolean(lua_State* L, const std::string &name, bool value);
	static void registerGlobalMethod(lua_State* L, const std::string &functionName, lua_CFunction func);
	static void registerGlobalVariable(lua_State* L, const std::string &name, lua_Number value);
	static void registerGlobalString(lua_State* L, const std::string &variable, const std::string &name);

	static int luaUserdataCompare(lua_State* L);
	static int luaGarbageCollection(lua_State* L);

	static ScriptEnvironment scriptEnv[16];
	static int32_t scriptEnvIndex;
	static int validateDispatcherContext(std::string_view fncName);
};
