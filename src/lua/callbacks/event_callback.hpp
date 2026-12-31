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
	#include <memory>
	#include <string>
	#include <type_traits>
	#include <utility>
#endif

#include "items/items_definitions.hpp"
#include "lua/callbacks/callbacks_definitions.hpp"
#include "lua/scripts/luascript.hpp"
#include "lua/scripts/script_function.hpp"

class Item;

struct CombatDamage;

/// A number of the caller that a script can replace: std::ref() of a number or of an enum.
template <typename T>
struct IsNumberReference : std::false_type { };
template <typename T>
struct IsNumberReference<std::reference_wrapper<T>> : std::bool_constant<std::is_arithmetic_v<T> || std::is_enum_v<T>> { };

/**
 * A function that a script registered for one event of the server, with its name and its place in the order.
 *
 * ScriptFunction makes the call. This class has only what is special in these events: the damage that a script can change, the numbers
 * that it can replace, and the reason of a refusal.
 */
class EventCallback {
public:
	EventCallback(std::string name, bool skipDuplicationCheck) :
		m_name(std::move(name)), m_skipDuplicationCheck(skipDuplicationCheck) { }

	/// Takes the function on the top of the Lua stack. With any other value there the callback has no function.
	bool loadFunction() {
		return m_function.bindFromStack("EventCallback");
	}
	[[nodiscard]] bool hasFunction() const {
		return m_function.isBound();
	}
	/// A callback that lost its function is skipped, which is not a refusal. It writes a warning.
	[[nodiscard]] bool canExecute() const;

	[[nodiscard]] const std::string &getName() const {
		return m_name;
	}
	/// If other callbacks of the same event can have its name.
	[[nodiscard]] bool skipDuplicationCheck() const {
		return m_skipDuplicationCheck;
	}

	[[nodiscard]] EventCallback_t getType() const {
		return m_type;
	}
	void setType(EventCallback_t type) {
		m_type = type;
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
	[[nodiscard]] bool execute(const Args &... args) const {
		return m_function.callForAnswer(describe, toScript(args)...);
	}

	/// For events that ask for a reason: the script returns a ReturnValue, or a boolean as in execute().
	template <typename... Args>
	[[nodiscard]] ReturnValue executeForReason(const Args &... args) const;

	/// For events that let the script change numbers: its results replace the arguments given with std::ref(), in order.
	/// A result that is not a number keeps the argument as it is.
	template <typename... Args>
	void executeForNumbers(const Args &... args) const;

private:
	/// The damage as a table of the script. What the script wrote in it goes back to the damage when this object ends, which is after
	/// the call, also when the script had an error.
	class DamageTable {
	public:
		explicit DamageTable(CombatDamage &damage);
		~DamageTable();
		DamageTable(const DamageTable &) = delete;
		DamageTable &operator=(const DamageTable &) = delete;

		void push(lua_State* L) const;

	private:
		/// Returns the number of the new table in the registry of Lua.
		static int create(const CombatDamage &damage);

		CombatDamage &m_damage;
		int m_reference;
	};

	/// In these events an item that is missing is nil.
	struct ItemOrNil {
		const std::shared_ptr<Item> &item;

		void push(lua_State* L) const;
	};

	/// The beginning of the message for when too many scripts call each other.
	static std::string describe();

	/// What the script receives for an argument of the server.
	template <typename T>
	static decltype(auto) toScript(const T &argument);

	static ReturnValue readReason(lua_State* L);
	/// A result that does not fit becomes the nearest number that does, and one that is not a number changes nothing.
	template <typename NumberT>
	static void setNumber(NumberT &number, lua_Number result);
	template <typename T>
	static void readNumberResult(lua_State* L, const T &argument, int &index);

	std::string m_name;
	ScriptFunction m_function;
	EventCallback_t m_type = EventCallback_t::none;
	int32_t m_priority = 0;
	bool m_skipDuplicationCheck;
};

template <typename T>
decltype(auto) EventCallback::toScript(const T &argument) {
	static_assert(!std::is_same_v<T, CombatDamage>, "give the damage with std::ref(), so the script can change it");
	if constexpr (std::is_same_v<T, std::reference_wrapper<CombatDamage>>) {
		return DamageTable(argument.get());
	} else if constexpr (std::is_same_v<T, std::shared_ptr<Item>>) {
		return ItemOrNil { argument };
	} else if constexpr (IsNumberReference<T>::value) {
		return argument.get();
	} else {
		return (argument);
	}
}

template <typename... Args>
ReturnValue EventCallback::executeForReason(const Args &... args) const {
	auto reason = RETURNVALUE_NOTPOSSIBLE;
	const auto read = [&reason](lua_State* L) {
		reason = readReason(L);
	};
	m_function.callForResults<1, ScriptFunction::Latency::Measured>(describe, read, toScript(args)...);
	return reason;
}

template <typename... Args>
void EventCallback::executeForNumbers(const Args &... args) const {
	constexpr int results = kNumberReferences<Args...>;
	static_assert(results > 0, "no argument was given with std::ref()");
	const auto read = [&args...](lua_State* L) {
		int index = -results;
		(readNumberResult(L, args, index), ...);
	};
	m_function.callForResults<results, ScriptFunction::Latency::Measured>(describe, read, toScript(args)...);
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

template <typename T>
void EventCallback::readNumberResult([[maybe_unused]] lua_State* L, [[maybe_unused]] const T &argument, [[maybe_unused]] int &index) {
	if constexpr (IsNumberReference<T>::value) {
		if (lua_isnumber(L, index)) {
			setNumber(argument.get(), lua_tonumber(L, index));
		}
		++index;
	}
}
