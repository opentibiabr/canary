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
	#include <functional>
	#include <string>
	#include <string_view>
	#include <type_traits>
	#include <utility>
	#include <vector>
#endif

#include "lua/callbacks/event_signatures.hpp"

struct lua_State;
class Extensions;

/**
 * @brief What an extension sees while its entry point runs.
 *
 * @details An extension's entry point, AddExtension_<name>(ExtensionContext &), registers
 * its callbacks here. The context is only valid during that call; do not keep it.
 *
 * Lifetime rules (see docs/systems/extensions/system-contract.md):
 * - the registry owns every callback and releases all of them in
 *   Extensions::runShutdown();
 * - a callback must not capture a raw pointer to an object that can die before
 *   shutdown; extension state is owned by the extension (a static object or a
 *   std::shared_ptr captured by value);
 * - an extension cancels its own dispatcher events in its onShutdown callback.
 */
class ExtensionContext {
public:
	using Callback = std::function<void()>;
	using LuaCallback = std::function<void(lua_State*)>;

	ExtensionContext(const ExtensionContext &) = delete;
	ExtensionContext &operator=(const ExtensionContext &) = delete;

	/// Runs once, on the dispatcher thread, after the map and all scripts are loaded.
	void onStartup(Callback callback);
	/// Runs once, in reverse extension order, for each extension whose onStartup was entered: at GAME_STATE_SHUTDOWN
	/// before players are removed, or on the dispatcher thread after a failed startup.
	void onShutdown(Callback callback);
	/// Runs once with the global Lua state, before the first script is loaded. The state is never closed by /reload.
	void onLuaInit(LuaCallback callback);

	/**
	 * Subscribes to an event declared in event_signatures.hpp. The subscriber must be callable
	 * as EventSignature<E>::Fn; it runs after the Lua callbacks of the event, on the thread that
	 * dispatches it. Cold and Warm events only: a Hot event needs subscribeHot().
	 */
	template <EventCallback_t E, typename F>
	void subscribe(F &&subscriber) {
		static_assert(EventSignature<E>::kCost != EventCost::Hot, "a Hot event needs subscribeHot(subscriber, reason)");
		addSubscriber<E>(std::forward<F>(subscriber));
	}

	/// Subscribes to any declared event, Hot included; the reason is logged at startup.
	template <EventCallback_t E, typename F>
	void subscribeHot(F &&subscriber, std::string_view reason) {
		logHotSubscription(E, reason);
		addSubscriber<E>(std::forward<F>(subscriber));
	}

	[[nodiscard]] const std::string &name() const;

private:
	friend class Extensions;
	ExtensionContext(Extensions &registry, std::size_t index);

	template <EventCallback_t E, typename F>
	void addSubscriber(F &&subscriber) {
		static_assert(std::is_constructible_v<typename NativeSubscribers<E>::Function, F>, "subscriber does not match EventSignature<E> (event_signatures.hpp)");
		NativeSubscribers<E>::list.emplace_back(std::forward<F>(subscriber));
		addSubscriberRelease(&NativeSubscribers<E>::clear);
	}
	void addSubscriberRelease(void (*release)());
	void logHotSubscription(EventCallback_t event, std::string_view reason) const;

	Extensions &registry;
	std::size_t index;
};

/**
 * @brief Registry of the extensions compiled into the server (FEATURE_EXTENSIONS).
 *
 * @details Extensions are added once at startup by the generated loadExtensions().
 * All run* functions are called on the dispatcher thread.
 */
class Extensions {
public:
	using EntryPoint = void (*)(ExtensionContext &);

	Extensions() = default;
	Extensions(const Extensions &) = delete;
	Extensions &operator=(const Extensions &) = delete;

	static Extensions &getInstance();

	/// Records an extension and calls its entry point.
	void add(std::string_view name, EntryPoint entryPoint);

	/// Runs once. If a callback throws, the later extensions are not started and a std::runtime_error naming the extension is thrown.
	void runStartup();
	/// Idempotent. Runs the onShutdown callbacks of every extension whose onStartup was called (also if it threw), then
	/// releases every callback and event subscriber.
	void runShutdown();
	void runLuaInit(lua_State* L);
	/// Loads extensions/<name>/data/scripts of every extension that has that folder.
	bool loadScripts(bool reload);

	[[nodiscard]] std::size_t size() const;
	[[nodiscard]] std::vector<std::string> names() const;

private:
	friend class ExtensionContext;

	struct Extension {
		std::string name;
		std::vector<ExtensionContext::Callback> startup;
		std::vector<ExtensionContext::Callback> shutdown;
		std::vector<ExtensionContext::LuaCallback> luaInit;
		bool started = false;
	};

	std::vector<Extension> extensions;
	// NativeSubscribers<E>::clear of every event an extension subscribed to, called by runShutdown().
	std::vector<void (*)()> subscriberReleases;
	bool started = false;
	bool stopped = false;

	// runStartup() / runLuaInit() in progress: runShutdown() then defers releaseCallbacks() to the guard.
	struct LifecycleGuard {
		explicit LifecycleGuard(Extensions &registry);
		~LifecycleGuard();
		LifecycleGuard(const LifecycleGuard &) = delete;
		LifecycleGuard &operator=(const LifecycleGuard &) = delete;
		Extensions &registry;
	};
	void releaseCallbacks();
	static bool loadExtensionScripts(const std::string &name, bool reload);
	uint32_t lifecycleDepth = 0;
	bool releasePending = false;
};

constexpr auto g_extensions = Extensions::getInstance;

/// Defined in the ExtensionsLoader.cpp that CMake generates from extensions/ExtensionsLoader.cpp.in.
void loadExtensions(Extensions &extensions);
