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
 * ModuleContext::subscribeHot() with a reason and is logged at startup.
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
CANARY_EVENT(playerOnGainExperience, Warm, const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, uint64_t &, uint64_t &);

#undef CANARY_EVENT

/**
 * @brief The C++ subscribers of one event, filled by ModuleContext::subscribe() (FEATURE_MODULES).
 *
 * @details A subscriber returns true to continue. For events dispatched through
 * checkCallback<E>() or dispatchReturnValue<E>(), false cancels the action.
 */
template <EventCallback_t E>
struct NativeSubscribers {
	using Function = std::function<typename EventSignature<E>::Fn>;

	static inline std::vector<Function> list;

	static void clear() {
		list.clear();
		list.shrink_to_fit();
	}

	/// Calls every subscriber; used by EventsCallbacks::executeCallback<E>(). Does nothing without FEATURE_MODULES.
	template <typename... Args>
	static void notify([[maybe_unused]] Args &... args) {
#ifdef FEATURE_MODULES
		for (const auto &subscriber : list) {
			(void)subscriber(args...);
		}
#endif
	}

	/// False as soon as one subscriber refuses; used by checkCallback<E>() and dispatchReturnValue<E>().
	template <typename... Args>
	static bool allow([[maybe_unused]] Args &... args) {
#ifdef FEATURE_MODULES
		for (const auto &subscriber : list) {
			if (!subscriber(args...)) {
				return false;
			}
		}
#endif
		return true;
	}
};

/// True when a call site's arguments can be passed to the subscribers of E.
template <EventCallback_t E, typename... Args>
inline constexpr bool EventArgumentsMatch = std::is_invocable_r_v<bool, typename NativeSubscribers<E>::Function &, Args &...>;
