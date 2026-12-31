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
	#include <array>
	#include <cstddef>
	#include <memory>
	#include <vector>
#endif

#include "items/items_definitions.hpp"
#include "lua/callbacks/callbacks_definitions.hpp"
#include "lua/callbacks/event_callback.hpp"
#include "lua/callbacks/event_signatures.hpp"

/**
 * The functions that the scripts registered for the events of the server, and the three ways to raise an event.
 *
 * A script can register functions or load all the scripts again while an event runs. The event goes on with the functions that it had
 * when it began, and the next event has the new ones.
 */
class EventsCallbacks {
public:
	EventsCallbacks() = default;

	// Delete copy constructor and assignment operator
	EventsCallbacks(const EventsCallbacks &) = delete;
	EventsCallbacks &operator=(const EventsCallbacks &) = delete;

	static EventsCallbacks &getInstance();

	/// Adds it after the ones with the same or a higher priority. Returns false, and adds nothing, when the event already has a callback
	/// with this name and the new one does not allow it.
	[[nodiscard]] bool addCallback(const std::shared_ptr<EventCallback> &callback);

	void clear();

	/// For events that ask permission. The first refusal is the end.
	template <typename... Args>
	[[nodiscard]] bool checkCallback(EventCallback_t eventType, const Args &... args) const {
		return visit(eventType, [&args...](const EventCallback &callback) {
			return callback.execute(args...);
		});
	}

	/// For events that only tell what happened. The numbers given with std::ref() can come back with other values.
	template <typename... Args>
	void executeCallback(EventCallback_t eventType, const Args &... args) const {
		(void)visit(eventType, [&args...](const EventCallback &callback) {
			if constexpr (EventCallback::kNumberReferences<Args...> > 0) {
				callback.executeForNumbers(args...);
			} else {
				(void)callback.execute(args...);
			}
			return true;
		});
	}

	/// For events that ask for a reason. The first one that is not RETURNVALUE_NOERROR is the end.
	template <typename... Args>
	[[nodiscard]] ReturnValue dispatchReturnValue(EventCallback_t eventType, const Args &... args) const {
		auto reason = RETURNVALUE_NOERROR;
		(void)visit(eventType, [&reason, &args...](const EventCallback &callback) {
			reason = callback.executeForReason(args...);
			return reason == RETURNVALUE_NOERROR;
		});
		return reason;
	}

	// Typed forms of the three templates above, for events declared in event_signatures.hpp: Lua callbacks
	// first, through the templates above, then the C++ subscribers (FEATURE_EXTENSIONS only).
	template <EventCallback_t E, typename... Args>
	void executeCallback(Args &&... args) {
		static_assert(EventArgumentsMatch<E, Args...>, "call-site arguments do not match EventSignature<E> (event_signatures.hpp)");
		executeCallback(E, args...);
		NativeSubscribers<E>::notify(args...);
	}

	template <EventCallback_t E, typename... Args>
	[[nodiscard]] bool checkCallback(Args &&... args) {
		static_assert(EventArgumentsMatch<E, Args...>, "call-site arguments do not match EventSignature<E> (event_signatures.hpp)");
		return checkCallback(E, args...) && NativeSubscribers<E>::allow(args...);
	}

	template <EventCallback_t E, typename... Args>
	ReturnValue dispatchReturnValue(Args &&... args) {
		static_assert(EventArgumentsMatch<E, Args...>, "call-site arguments do not match EventSignature<E> (event_signatures.hpp)");
		const auto result = dispatchReturnValue(E, args...);
		return result == RETURNVALUE_NOERROR && !NativeSubscribers<E>::allow(args...) ? RETURNVALUE_NOTPOSSIBLE : result;
	}

private:
	using CallbackList = std::vector<std::shared_ptr<EventCallback>>;

	/// Visits the callbacks of an event in their order, until the visitor returns false. Then this returns false too.
	template <typename Visitor>
	bool visit(EventCallback_t eventType, const Visitor &visitor) const {
		const auto &registered = m_callbacks[static_cast<size_t>(eventType)];
		if (!registered) {
			return true;
		}

		// This copy keeps the list while the scripts run, also when one of them loads the scripts again.
		const auto callbacks = registered;
		return std::ranges::all_of(*callbacks, [&visitor](const auto &callback) {
			return !callback->canExecute() || visitor(*callback);
		});
	}

	/// The list of each event, or nothing when it has no callback. A list never changes: a new callback makes a new list.
	std::array<std::shared_ptr<const CallbackList>, static_cast<size_t>(EventCallback_t::last) + 1> m_callbacks;
};

constexpr auto g_callbacks = EventsCallbacks::getInstance;
