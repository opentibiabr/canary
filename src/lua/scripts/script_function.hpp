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
	#include <cstdint>
	#include <memory>
	#include <string>
	#include <string_view>
	#include <type_traits>
#endif

class Container;
class Creature;
class Cylinder;
class Item;
class ItemType;
class Monster;
class Npc;
class Party;
class Player;
class Thing;
class Tile;
class Zone;

struct CombatDamage;
struct Outfit_t;
struct Position;
struct lua_State;

/// An argument that knows how to put itself in the Lua stack.
template <typename T>
concept PushesItself = requires(const T &argument, lua_State* L) { argument.push(L); };

/**
 * A function that a script gave to the server. It is a small value: the function stays in the interface of the scripts, and this
 * class keeps its number and knows how to call it.
 *
 * The calls differ only in what they do with the answer. All of them take a script environment, push the function and the arguments,
 * call, report an error of the script and release the environment.
 *
 * The first argument of a call is a function that returns the beginning of the message for when too many scripts are already
 * calling each other. It runs only then, so a normal call does not build any text.
 */
class ScriptFunction {
public:
	/// If the time of a call goes to the metric lua_latency. The other forms of call are always measured.
	enum class Latency : uint8_t {
		Ignored,
		Measured,
	};

	/// Takes the function on the top of the Lua stack. With any other value there it logs an error with the name of the owner,
	/// forgets the function of before and returns false.
	bool bindFromStack(std::string_view owner);

	void reset() {
		m_id = noFunction;
	}

	[[nodiscard]] bool isBound() const {
		return m_id != noFunction;
	}

	/// The file and the function of the script, for the messages.
	[[nodiscard]] std::string getFile() const;

	/// For a script that answers yes or no. False, nil, nothing, an error and a call that could not be made are "no".
	template <typename DescribeCaller, typename... Args>
	[[nodiscard]] bool callForAnswer(const DescribeCaller &describeCaller, const Args &... args) const;

	/// For a script that does not answer.
	template <typename DescribeCaller, typename... Args>
	void call(const DescribeCaller &describeCaller, const Args &... args) const;

	/// For a script that returns values. The reader receives the Lua state with exactly that number of values on the top, nil for
	/// the missing ones, and must leave them there. It does not run after an error or when the call could not be made.
	template <int results, Latency latency = Latency::Ignored, typename DescribeCaller, typename ReadResults, typename... Args>
	void callForResults(const DescribeCaller &describeCaller, const ReadResults &readResults, const Args &... args) const;

private:
	static constexpr int32_t noFunction = 0;

	/// Takes the environment and pushes the function. Without a free environment it returns nothing and there is nothing to release.
	[[nodiscard]] lua_State* begin() const;
	static void reportOverflow(const std::string &caller);

	/// Each one calls the function, and releases the environment. The second one releases it only when the call failed.
	[[nodiscard]] static bool finishWithAnswer(int parameters);
	static void finish(int parameters);
	[[nodiscard]] static bool runForResults(lua_State* L, int parameters, int results, Latency latency);
	static void releaseResults(lua_State* L, int results);

	[[nodiscard]] static int countValues(lua_State* L);
	/// Returns how many values are on the stack for these arguments, because one argument can be more than one value.
	template <typename... Args>
	[[nodiscard]] static int pushArguments(lua_State* L, const Args &... args);

	/// An object that is missing is nil.
	static void pushArgument(lua_State* L, const std::shared_ptr<Player> &player);
	static void pushArgument(lua_State* L, const std::shared_ptr<Monster> &monster);
	static void pushArgument(lua_State* L, const std::shared_ptr<Npc> &npc);
	static void pushArgument(lua_State* L, const std::shared_ptr<Creature> &creature);
	static void pushArgument(lua_State* L, const std::shared_ptr<Party> &party);
	static void pushArgument(lua_State* L, const std::shared_ptr<Container> &container);
	static void pushArgument(lua_State* L, const std::shared_ptr<Tile> &tile);
	static void pushArgument(lua_State* L, const std::shared_ptr<Zone> &zone);
	static void pushArgument(lua_State* L, const std::shared_ptr<Thing> &thing);
	/// The place that is in no map, where items come from and go to, is true.
	static void pushArgument(lua_State* L, const std::shared_ptr<Cylinder> &cylinder);
	static void pushArgument(lua_State* L, const ItemType* itemType);
	/// Only an item that is missing is not nil: it is a table with zeros.
	static void pushArgument(lua_State* L, const std::shared_ptr<Item> &item);
	/// Five values: the primary value and type, the secondary value and type, and the origin.
	static void pushArgument(lua_State* L, const CombatDamage &damage);
	static void pushArgument(lua_State* L, const Position &position);
	static void pushArgument(lua_State* L, const Outfit_t &outfit);
	static void pushArgument(lua_State* L, const std::string &text);
	/// For what only one group of scripts receives: an argument with its own function push().
	template <PushesItself T>
	static void pushArgument(lua_State* L, const T &argument) {
		argument.push(L);
	}
	template <typename T>
		requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
	static void pushArgument(lua_State* L, T value);
	static void pushNumber(lua_State* L, double number);
	static void pushBoolean(lua_State* L, bool value);

	int32_t m_id = noFunction;
};

template <typename DescribeCaller, typename... Args>
bool ScriptFunction::callForAnswer(const DescribeCaller &describeCaller, const Args &... args) const {
	auto* L = begin();
	if (!L) {
		reportOverflow(describeCaller());
		return false;
	}
	return finishWithAnswer(pushArguments(L, args...));
}

template <typename DescribeCaller, typename... Args>
void ScriptFunction::call(const DescribeCaller &describeCaller, const Args &... args) const {
	auto* L = begin();
	if (!L) {
		reportOverflow(describeCaller());
		return;
	}
	finish(pushArguments(L, args...));
}

template <int results, ScriptFunction::Latency latency, typename DescribeCaller, typename ReadResults, typename... Args>
void ScriptFunction::callForResults(const DescribeCaller &describeCaller, const ReadResults &readResults, const Args &... args) const {
	auto* L = begin();
	if (!L) {
		reportOverflow(describeCaller());
		return;
	}
	if (runForResults(L, pushArguments(L, args...), results, latency)) {
		readResults(L);
		releaseResults(L, results);
	}
}

template <typename... Args>
int ScriptFunction::pushArguments(lua_State* L, const Args &... args) {
	const int before = countValues(L);
	(pushArgument(L, args), ...);
	return countValues(L) - before;
}

template <typename T>
	requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
void ScriptFunction::pushArgument(lua_State* L, T value) {
	if constexpr (std::is_same_v<T, bool>) {
		pushBoolean(L, value);
	} else {
		pushNumber(L, static_cast<double>(value));
	}
}
