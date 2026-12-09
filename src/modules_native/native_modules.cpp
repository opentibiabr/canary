/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "modules_native/native_modules.hpp"

#include "lib/di/container.hpp"
#include "lua/scripts/scripts.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <exception>
	#include <filesystem>
	#include <ranges>
	#include <stdexcept>

	#include <magic_enum/magic_enum.hpp>
#endif

ModuleContext::ModuleContext(NativeModules &registry, std::size_t index) :
	registry(registry), index(index) { }

void ModuleContext::onStartup(Callback callback) {
	registry.modules[index].startup.emplace_back(std::move(callback));
}

void ModuleContext::onShutdown(Callback callback) {
	registry.modules[index].shutdown.emplace_back(std::move(callback));
}

void ModuleContext::onLuaInit(LuaCallback callback) {
	registry.modules[index].luaInit.emplace_back(std::move(callback));
}

const std::string &ModuleContext::name() const {
	return registry.modules[index].name;
}

void ModuleContext::addSubscriberRelease(void (*release)()) {
	if (std::ranges::find(registry.subscriberReleases, release) == registry.subscriberReleases.end()) {
		registry.subscriberReleases.emplace_back(release);
	}
}

void ModuleContext::logHotSubscription(EventCallback_t event, std::string_view reason) const {
	g_logger().warn("[modules] {} subscribes to the hot event {}: {}", name(), magic_enum::enum_name(event), reason);
}

void logNativeSubscriberError(EventCallback_t event, const char* what) {
	g_logger().error("[modules] a subscriber of {} threw: {}", magic_enum::enum_name(event), what);
}

NativeModules &NativeModules::getInstance() {
	return inject<NativeModules>();
}

void NativeModules::add(std::string_view name, EntryPoint entryPoint) {
	modules.emplace_back(Module { .name = std::string(name) });
	ModuleContext context(*this, modules.size() - 1);
	entryPoint(context);
	g_logger().info("[modules] loaded: {}", name);
}

void NativeModules::runStartup() {
	if (started) {
		return;
	}
	started = true;
	// A throwing callback stops the startup: the modules after it are not started (and get no onShutdown), and
	// the exception, renamed with the module, goes to the caller, which fails the server start.
	for (auto &module : modules) {
		module.started = true;
		for (const auto &callback : module.startup) {
			try {
				callback();
			} catch (const std::exception &e) {
				throw std::runtime_error(fmt::format("{}: onStartup threw: {}", module.name, e.what()));
			} catch (...) {
				throw std::runtime_error(fmt::format("{}: onStartup threw an unknown exception", module.name));
			}
		}
	}
}

void NativeModules::runShutdown() {
	if (stopped) {
		return;
	}
	stopped = true;
	if (started) {
		// A throwing callback is logged and skipped: the other callbacks, the releases below and the
		// shutdown saves in Game::setGameState() must still run.
		for (const auto &module : std::views::reverse(modules)) {
			if (!module.started) {
				continue;
			}
			for (const auto &callback : module.shutdown) {
				try {
					callback();
				} catch (const std::exception &e) {
					g_logger().error("[modules] {}: onShutdown threw: {}", module.name, e.what());
				} catch (...) {
					g_logger().error("[modules] {}: onShutdown threw an unknown exception", module.name);
				}
			}
		}
	}
	for (auto &module : modules) {
		module.startup.clear();
		module.shutdown.clear();
		module.luaInit.clear();
	}
	for (const auto release : subscriberReleases) {
		release();
	}
	subscriberReleases.clear();
}

void NativeModules::runLuaInit(lua_State* L) {
	for (const auto &module : modules) {
		for (const auto &callback : module.luaInit) {
			callback(L);
		}
	}
}

bool NativeModules::loadScripts(bool reload) {
	bool result = true;
	for (const auto &module : modules) {
		const auto folder = "modules/" + module.name + "/data/scripts";
		if (!std::filesystem::is_directory(std::filesystem::current_path() / folder)) {
			continue;
		}
		// Like the core: data/scripts/lib first as libraries, then the rest (which skips lib/ and events/).
		const auto libFolder = folder + "/lib";
		if (std::filesystem::is_directory(std::filesystem::current_path() / libFolder) && !g_scripts().loadScripts(libFolder, true, false)) {
			g_logger().error("[modules] {}: failed to load scripts from {}", module.name, libFolder);
			result = false;
		}
		if (!g_scripts().loadScripts(folder, false, reload)) {
			g_logger().error("[modules] {}: failed to load scripts from {}", module.name, folder);
			result = false;
		}
	}
	return result;
}

std::size_t NativeModules::size() const {
	return modules.size();
}

std::vector<std::string> NativeModules::names() const {
	std::vector<std::string> result;
	result.reserve(modules.size());
	for (const auto &module : modules) {
		result.emplace_back(module.name);
	}
	return result;
}
