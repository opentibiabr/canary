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
	#include <vector>
#endif

struct lua_State;
class NativeModules;

/**
 * @brief What a native module sees while its entry point runs.
 *
 * @details A module's entry point, AddModule_<name>(ModuleContext &), registers
 * its callbacks here. The context is only valid during that call; do not keep it.
 *
 * Lifetime rules (see docs/systems/native-modules/system-contract.md):
 * - the registry owns every callback and releases all of them in
 *   NativeModules::runShutdown();
 * - a callback must not capture a raw pointer to an object that can die before
 *   shutdown; module state is owned by the module (a static object or a
 *   std::shared_ptr captured by value);
 * - a module cancels its own dispatcher events in its onShutdown callback.
 */
class ModuleContext {
public:
	using Callback = std::function<void()>;
	using LuaCallback = std::function<void(lua_State*)>;

	ModuleContext(const ModuleContext &) = delete;
	ModuleContext &operator=(const ModuleContext &) = delete;

	/// Runs once, on the dispatcher thread, after the map and all scripts are loaded.
	void onStartup(Callback callback);
	/// Runs once at GAME_STATE_SHUTDOWN, before players are removed, in reverse module order.
	void onShutdown(Callback callback);
	/// Runs once with the global Lua state, before the first script is loaded. The state is never closed by /reload.
	void onLuaInit(LuaCallback callback);

	[[nodiscard]] const std::string &name() const;

private:
	friend class NativeModules;
	ModuleContext(NativeModules &registry, std::size_t index);

	NativeModules &registry;
	std::size_t index;
};

/**
 * @brief Registry of the native modules compiled into the server (FEATURE_MODULES).
 *
 * @details Modules are added once at startup by the generated loadNativeModules().
 * All run* functions are called on the dispatcher thread.
 */
class NativeModules {
public:
	using EntryPoint = void (*)(ModuleContext &);

	NativeModules() = default;
	NativeModules(const NativeModules &) = delete;
	NativeModules &operator=(const NativeModules &) = delete;

	static NativeModules &getInstance();

	/// Records a module and calls its entry point.
	void add(std::string_view name, EntryPoint entryPoint);

	void runStartup();
	/// Idempotent. Runs the onShutdown callbacks (only if onStartup ran), then releases every callback.
	void runShutdown();
	void runLuaInit(lua_State* L);
	/// Loads modules/<name>/data/scripts of every module that has that folder.
	bool loadScripts(bool reload);

	[[nodiscard]] std::size_t size() const;
	[[nodiscard]] std::vector<std::string> names() const;

private:
	friend class ModuleContext;

	struct Module {
		std::string name;
		std::vector<ModuleContext::Callback> startup;
		std::vector<ModuleContext::Callback> shutdown;
		std::vector<ModuleContext::LuaCallback> luaInit;
	};

	std::vector<Module> modules;
	bool started = false;
	bool stopped = false;
};

constexpr auto g_nativeModules = NativeModules::getInstance;

/// Defined in the ModulesLoader.cpp that CMake generates from modules/ModulesLoader.cpp.in.
void loadNativeModules(NativeModules &modules);
