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
	#include <algorithm>
	#include <cmath>
	#include <functional>
	#include <limits>
	#include <type_traits>
	#include <utility>
	#include <vector>
#endif

#include "lua/callbacks/callbacks_definitions.hpp"
#include "lua/scripts/luascript.hpp"

class Creature;
class Player;
class Tile;
class Party;
class ItemType;
class Monster;
class Zone;
class Thing;
class Item;
class Cylinder;
class Npc;
class Container;

struct lua_State;
struct Position;
struct CombatDamage;
struct Outfit_t;

enum Direction : uint8_t;
enum ReturnValue : uint16_t;
enum SpeakClasses : uint8_t;
enum Slots_t : uint8_t;
enum ZoneType_t : uint8_t;
enum skills_t : int8_t;
enum CombatType_t : uint8_t;
enum CombatOrigin : uint8_t;
enum TextColor_t : uint8_t;

/// A number of the caller that a script can replace: std::ref() of a number or of an enum.
template <typename T>
struct IsNumberReference : std::false_type { };
template <typename T>
struct IsNumberReference<std::reference_wrapper<T>> : std::bool_constant<std::is_arithmetic_v<T> || std::is_enum_v<T>> { };

/**
 * @class EventCallback
 * @brief Represents an individual event callback within the game.
 *
 * @details This class encapsulates a specific event callback, allowing for the definition,
 * registration, and execution of custom behavior tied to specific game events.
 * @note It inherits from the Script class, providing scripting capabilities.
 */
class EventCallback {
private:
	EventCallback_t m_callbackType = EventCallback_t::none; ///< The type of the event callback.
	std::string m_scriptTypeName; ///< The name associated with the script type.
	std::string m_callbackName; ///< The name of the callback.
	bool m_skipDuplicationCheck = false; ///< Whether the callback is silent error for already registered log error.

	int32_t m_scriptId { kInvalidScriptId };
	bool m_enabled = true;
	int32_t m_priority = 0;
	LuaScriptInterface* m_scriptInterface = nullptr; ///< Non-owning pointer to script interface.

	struct DamageRef {
		CombatDamage* damage;
		int registryIndex;
	};

	/// Reserves the script environment and pushes the function. When it returns false there is nothing to release.
	[[nodiscard]] bool beginCall() const;
	/// A result that does not fit becomes the nearest number that does, and one that is not a number changes nothing.
	template <typename NumberT>
	static void setNumber(NumberT &number, lua_Number result);
	template <typename ArgT>
	static void readNumberResult(lua_State* L, ArgT &arg, int &index);

	template <typename ArgT>
	static void pushCallbackArgument(lua_State* L, ArgT &&arg, std::vector<DamageRef> &damageRefs, int &argc);
	static void pushDamageReference(lua_State* L, CombatDamage &damage, std::vector<DamageRef> &damageRefs, int &argc);
	static void applyDamageReferences(lua_State* L, const std::vector<DamageRef> &damageRefs);
	static void updateDamageEntry(lua_State* L, int index, const char* field, CombatType_t &type, int32_t &value);
	static void updateDamageOrigin(lua_State* L, int index, CombatOrigin &origin);
	static void updateDamageCritical(lua_State* L, int index, bool &critical);
	template <typename T>
	static void updateNumberField(lua_State* L, int index, const char* field, T &value);
	static void updateBooleanField(lua_State* L, int index, const char* field, bool &value);

	static void pushArgument(lua_State* L, const std::shared_ptr<Player> &player);
	static void pushArgument(lua_State* L, const std::shared_ptr<Item> &item);
	static void pushArgument(lua_State* L, const std::shared_ptr<Creature> &creature);
	static void pushArgument(lua_State* L, const std::shared_ptr<Party> &party);
	static void pushArgument(lua_State* L, const std::shared_ptr<Monster> &monster);
	static void pushArgument(lua_State* L, const std::shared_ptr<Container> &container);
	static void pushArgument(lua_State* L, const std::shared_ptr<Zone> &zone);
	static void pushArgument(lua_State* L, const std::shared_ptr<Tile> &tile);
	static void pushArgument(lua_State* L, const std::shared_ptr<Thing> &thing);
	static void pushArgument(lua_State* L, const std::shared_ptr<Cylinder> &cylinder);
	static void pushArgument(lua_State* L, const ItemType* itemType);
	static void pushArgument(lua_State* L, CombatDamage &damage);
	static void pushArgument(lua_State* L, const Position &position);
	static void pushArgument(lua_State* L, const Outfit_t &outfit);
	static void pushArgument(lua_State* L, const std::string &value);
	static void pushArgument(lua_State* L, int32_t value);
	static void pushArgument(lua_State* L, uint32_t value);
	static void pushArgument(lua_State* L, uint64_t value);
	static void pushArgument(lua_State* L, uint8_t value);
	static void pushArgument(lua_State* L, std::reference_wrapper<CombatDamage> value);
	static void pushArgument(lua_State* L, bool value);
	static void pushArgument(lua_State* L, Direction value);
	static void pushArgument(lua_State* L, ReturnValue value);
	static void pushArgument(lua_State* L, SpeakClasses value);
	static void pushArgument(lua_State* L, Slots_t value);
	static void pushArgument(lua_State* L, ZoneType_t value);
	static void pushArgument(lua_State* L, skills_t value);
	static void pushArgument(lua_State* L, CombatType_t value);
	static void pushArgument(lua_State* L, TextColor_t value);

public:
	static constexpr int32_t kInvalidScriptId = -1;

	explicit EventCallback(const std::string &callbackName, bool skipDuplicationCheck, LuaScriptInterface* interface = nullptr);

	[[nodiscard]] LuaScriptInterface* getScriptInterface() const noexcept;
	bool loadScriptId();
	[[nodiscard]] int32_t getScriptId() const noexcept;
	void setScriptId(int32_t newScriptId) noexcept;
	[[nodiscard]] bool isLoadedScriptId() const noexcept;
	[[nodiscard]] bool canExecute() const;

	void setEnabled(bool enabled) noexcept {
		m_enabled = enabled;
	}
	[[nodiscard]] bool isEnabled() const noexcept {
		return m_enabled;
	}

	/// It receives the number of the script, to be limited before it becomes an integer. One that is not a number changes nothing.
	void setPriority(lua_Number priority) noexcept {
		if (!std::isnan(priority)) {
			m_priority = static_cast<int32_t>(std::clamp<lua_Number>(priority, -1000, 1000));
		}
	}
	[[nodiscard]] int32_t getPriority() const noexcept {
		return m_priority;
	}

	/// How many numbers of these arguments the script can replace.
	template <typename... Args>
	static constexpr int kNumberReferences = (0 + ... + static_cast<int>(IsNumberReference<std::remove_cvref_t<Args>>::value));

	/// For events that ask permission: false, nothing or an error in the script refuses.
	template <typename... Args>
	[[nodiscard]] bool execute(Args &&... args) const;

	/// For events that ask for a reason: the script returns a ReturnValue, or a boolean as in execute().
	template <typename... Args>
	[[nodiscard]] ReturnValue executeForReason(Args &&... args) const;

	/// For events that let the script change numbers: its results replace the arguments given with std::ref(), in order.
	/// A result that is not a number keeps the argument as it is.
	template <typename... Args>
	void executeForNumbers(Args &&... args) const;

	/**
	 * @brief Retrieves the callback name.
	 * @return The callback name as a string.
	 */
	[[nodiscard]] std::string getName() const;

	/**
	 * @brief Retrieves the skip registration status of the callback.
	 * @return True if the callback is true for skip duplication check and register again the event, false otherwise.
	 */
	[[nodiscard]] bool skipDuplicationCheck() const;

	/**
	 * @brief Sets the skip duplication check status for the callback.
	 * @param skip True to skip duplication check, false otherwise.
	 */
	void setSkipDuplicationCheck(bool skip);

	/**
	 * @brief Retrieves the script type name.
	 * @return The script type name as a string.
	 */
	[[nodiscard]] std::string getScriptTypeName() const;

	/**
	 * @brief Sets a new script type name.
	 * @param newName The new name to set for the script type.
	 */
	void setScriptTypeName(std::string_view newName);

	/**
	 * @brief Retrieves the type of the event callback.
	 * @return The type of the event callback as defined in the EventCallback_t enumeration.
	 */
	[[nodiscard]] EventCallback_t getType() const;

	/**
	 * @brief Sets the type of the event callback.
	 * @param type The new type to set, as defined in the EventCallback_t enumeration.
	 */
	void setType(EventCallback_t type);
};

template <typename... Args>
[[nodiscard]] bool EventCallback::execute(Args &&... args) const {
	if (!beginCall()) {
		return false;
	}

	lua_State* L = getScriptInterface()->getLuaState();
	std::vector<DamageRef> damageRefs;
	int argc = 0;
	(pushCallbackArgument(L, std::forward<Args>(args), damageRefs, argc), ...);

	const bool result = getScriptInterface()->callFunction(argc);

	applyDamageReferences(L, damageRefs);

	return result;
}

template <typename... Args>
[[nodiscard]] ReturnValue EventCallback::executeForReason(Args &&... args) const {
	if (!beginCall()) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	lua_State* L = getScriptInterface()->getLuaState();
	std::vector<DamageRef> damageRefs;
	int argc = 0;
	(pushCallbackArgument(L, std::forward<Args>(args), damageRefs, argc), ...);

	auto reason = RETURNVALUE_NOTPOSSIBLE;
	if (getScriptInterface()->callFunctionForResults(argc, 1)) {
		if (lua_isnumber(L, -1)) {
			// A negative number is not a reason, and it must not become RETURNVALUE_NOERROR.
			if (const auto number = lua_tonumber(L, -1); number >= 0) {
				setNumber(reason, number);
			}
		} else if (Lua::getBoolean(L, -1)) {
			reason = RETURNVALUE_NOERROR;
		}
		lua_pop(L, 1);
		Lua::resetScriptEnv();
	}

	applyDamageReferences(L, damageRefs);
	return reason;
}

template <typename... Args>
void EventCallback::executeForNumbers(Args &&... args) const {
	constexpr int results = kNumberReferences<Args...>;
	static_assert(results > 0, "no argument was given with std::ref()");
	if (!beginCall()) {
		return;
	}

	lua_State* L = getScriptInterface()->getLuaState();
	std::vector<DamageRef> damageRefs;
	int argc = 0;
	(pushCallbackArgument(L, args, damageRefs, argc), ...);

	if (getScriptInterface()->callFunctionForResults(argc, results)) {
		int index = -results;
		(readNumberResult(L, args, index), ...);
		lua_pop(L, results);
		Lua::resetScriptEnv();
	}

	applyDamageReferences(L, damageRefs);
}

template <typename NumberT>
void EventCallback::setNumber(NumberT &number, lua_Number result) {
	if constexpr (std::is_enum_v<NumberT>) {
		auto value = static_cast<std::underlying_type_t<NumberT>>(number);
		setNumber(value, result);
		number = static_cast<NumberT>(value);
	} else {
		using Limits = std::numeric_limits<NumberT>;
		if (std::isnan(result)) {
			return;
		}
		if (result <= static_cast<lua_Number>(Limits::lowest())) {
			number = Limits::lowest();
		} else if (result >= static_cast<lua_Number>(Limits::max())) {
			number = Limits::max();
		} else {
			number = static_cast<NumberT>(result);
		}
	}
}

template <typename ArgT>
void EventCallback::readNumberResult([[maybe_unused]] lua_State* L, [[maybe_unused]] ArgT &arg, [[maybe_unused]] int &index) {
	if constexpr (IsNumberReference<std::remove_cv_t<ArgT>>::value) {
		if (lua_isnumber(L, index)) {
			setNumber(arg.get(), lua_tonumber(L, index));
		}
		++index;
	}
}

template <typename ArgT>
void EventCallback::pushCallbackArgument(lua_State* L, ArgT &&arg, std::vector<DamageRef> &damageRefs, int &argc) {
	using ValueT = std::remove_cvref_t<ArgT>;
	if constexpr (std::is_same_v<ValueT, std::reference_wrapper<CombatDamage>>) {
		pushDamageReference(L, arg.get(), damageRefs, argc);
	} else if constexpr (std::is_same_v<ValueT, CombatDamage>) {
		auto &damage = const_cast<CombatDamage &>(arg);
		pushDamageReference(L, damage, damageRefs, argc);
	} else {
		pushArgument(L, std::forward<ArgT>(arg));
		++argc;
	}
}

inline void EventCallback::pushDamageReference(lua_State* L, CombatDamage &damage, std::vector<DamageRef> &damageRefs, int &argc) {
	pushArgument(L, damage);
	lua_pushvalue(L, -1);
	const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
	damageRefs.push_back(DamageRef { &damage, ref });
	++argc;
}

inline void EventCallback::applyDamageReferences(lua_State* L, const std::vector<DamageRef> &damageRefs) {
	for (const auto &entry : damageRefs) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, entry.registryIndex);
		if (lua_istable(L, -1)) {
			const int index = lua_gettop(L);
			updateDamageEntry(L, index, "primary", entry.damage->primary.type, entry.damage->primary.value);
			updateDamageEntry(L, index, "secondary", entry.damage->secondary.type, entry.damage->secondary.value);
			updateDamageOrigin(L, index, entry.damage->origin);
			updateDamageCritical(L, index, entry.damage->critical);
			updateNumberField(L, index, "lifeLeech", entry.damage->lifeLeech);
		}
		luaL_unref(L, LUA_REGISTRYINDEX, entry.registryIndex);
		lua_pop(L, 1);
	}
}

inline void EventCallback::updateDamageEntry(lua_State* L, int index, const char* field, CombatType_t &type, int32_t &value) {
	lua_getfield(L, index, field);
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		return;
	}

	updateNumberField(L, -1, "value", value);
	updateNumberField(L, -1, "type", type);
	lua_pop(L, 1);
}

inline void EventCallback::updateDamageOrigin(lua_State* L, int index, CombatOrigin &origin) {
	updateNumberField(L, index, "origin", origin);
}

inline void EventCallback::updateDamageCritical(lua_State* L, int index, bool &critical) {
	updateBooleanField(L, index, "critical", critical);
}

template <typename T>
void EventCallback::updateNumberField(lua_State* L, int index, const char* field, T &value) {
	lua_getfield(L, index, field);
	if (lua_isnumber(L, -1)) {
		value = Lua::getNumber<T>(L, -1);
	}
	lua_pop(L, 1);
}

inline void EventCallback::updateBooleanField(lua_State* L, int index, const char* field, bool &value) {
	lua_getfield(L, index, field);
	if (lua_isboolean(L, -1)) {
		value = Lua::getBoolean(L, -1);
	}
	lua_pop(L, 1);
}
