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
	#include <cstddef>
	#include <cstdint>
	#include <exception>
	#include <functional>
	#include <memory>
	#include <type_traits>
	#include <vector>
#endif

#include "lua/callbacks/callbacks_definitions.hpp"

class Creature;
class Player;

/**
 * @brief How often an event fires; decides how a C++ subscriber may register.
 *
 * Cold: rare (login, logout, startup). Warm: per gameplay action (experience,
 * an item moved). Hot: per tick, per step or per attack; a subscription needs
 * ExtensionContext::subscribeHot() with a reason and is logged at startup.
 */
enum class EventCost : uint8_t {
	Cold,
	Warm,
	Hot,
};

/**
 * @brief The C++ argument types of an event, declared once for the call site and the subscribers.
 *
 * @details An event without a CANARY_EVENT line below is not offered to C++ code:
 * using it with a typed executeCallback<E>() or a subscription does not compile.
 * To offer one more event, add its line here and convert its call site from
 * executeCallback(EventCallback_t::x, args...) to executeCallback<EventCallback_t::x>(args...).
 */
template <EventCallback_t E>
struct EventSignature;

#define CANARY_EVENT(eventName, cost, ...)                  \
	template <>                                             \
	struct EventSignature<EventCallback_t::eventName> {     \
		using Fn = bool(__VA_ARGS__);                       \
		static constexpr EventCost kCost = EventCost::cost; \
	}

CANARY_EVENT(playerOnLoginComplete, Cold, const std::shared_ptr<Player> &);
// (player, target, exp, rawExp). exp is the value before the bonuses, not what the player receives: Player:onGainExperience
// (data/events/scripts/player.lua: XP boost, stamina, low level bonus, base rate) and the hazard and animus mastery
// bonuses are applied after this event, so changing exp here changes their input.
CANARY_EVENT(playerOnGainExperience, Warm, const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, uint64_t &, uint64_t &);

#undef CANARY_EVENT

/// Logs an exception thrown by a C++ subscriber of an event (extensions.cpp, FEATURE_EXTENSIONS).
void logNativeSubscriberError(EventCallback_t event, const char* what);

/**
 * @brief The C++ subscribers of one event, filled by ExtensionContext::subscribe() (FEATURE_EXTENSIONS).
 *
 * @details A subscriber returns true to continue. For events dispatched through
 * checkCallback<E>() or dispatchReturnValue<E>(), false cancels the action.
 *
 * An exception thrown by a subscriber is caught and logged here and counts as
 * false (a refusal, like a Lua script error), so it never unwinds into the
 * engine call site. executeCallback<E>() ignores results and runs the next one.
 *
 * clear() during a dispatch (a subscriber that starts the shutdown) does not
 * destroy the running subscriber: the dispatch stops calling subscribers and
 * the list is released when the outermost dispatch returns.
 */
template <EventCallback_t E>
struct NativeSubscribers {
	using Function = std::function<typename EventSignature<E>::Fn>;

	static inline std::vector<Function> list;

	static void clear() {
		if (depth > 0) {
			releasePending = true;
			return;
		}
		list.clear();
		list.shrink_to_fit();
		releasePending = false;
	}

	/// Calls every subscriber; used by EventsCallbacks::executeCallback<E>(). Does nothing without FEATURE_EXTENSIONS.
	template <typename... Args>
	static void notify([[maybe_unused]] Args &... args) {
#ifdef FEATURE_EXTENSIONS
		if (list.empty()) {
			return;
		}
		(void)dispatch<false>(args...);
#endif
	}

	/// False as soon as one subscriber refuses; used by checkCallback<E>() and dispatchReturnValue<E>().
	template <typename... Args>
	static bool allow([[maybe_unused]] Args &... args) {
#ifdef FEATURE_EXTENSIONS
		if (list.empty()) {
			return true;
		}
		return dispatch<true>(args...);
#else
		return true;
#endif
	}

private:
	static inline uint32_t depth = 0;
	static inline bool releasePending = false;

	// Calls the subscribers in order; stops when clear() was requested and, if StopOnRefusal, at the first false.
	template <bool StopOnRefusal, typename... Args>
	static bool dispatch(Args &... args) {
		bool allowed = true;
		++depth;
		for (std::size_t i = 0; i < list.size() && !releasePending; ++i) {
			try {
				if (!list[i](args...)) {
					allowed = false;
				}
			} catch (const std::exception &e) {
				logNativeSubscriberError(E, e.what());
				allowed = false;
			} catch (...) {
				logNativeSubscriberError(E, "unknown exception");
				allowed = false;
			}
			// A throwing subscriber refuses, like a Lua callback with a script error.
			if constexpr (StopOnRefusal) {
				if (!allowed) {
					break;
				}
			}
		}
		if (--depth == 0 && releasePending) {
			clear();
		}
		return allowed;
	}
};

/// True when a call site's arguments can be passed to the subscribers of E.
template <EventCallback_t E, typename... Args>
inline constexpr bool EventArgumentsMatch = std::is_invocable_r_v<bool, typename NativeSubscribers<E>::Function &, Args &...>;
