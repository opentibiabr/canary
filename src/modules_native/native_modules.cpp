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
	#include <filesystem>
	#include <ranges>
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
	for (const auto &module : modules) {
		for (const auto &callback : module.startup) {
			callback();
		}
	}
}

void NativeModules::runShutdown() {
	if (stopped) {
		return;
	}
	stopped = true;
	if (started) {
		for (const auto &module : std::views::reverse(modules)) {
			for (const auto &callback : module.shutdown) {
				callback();
			}
		}
	}
	for (auto &module : modules) {
		module.startup.clear();
		module.shutdown.clear();
		module.luaInit.clear();
	}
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
