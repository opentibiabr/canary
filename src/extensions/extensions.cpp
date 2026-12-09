/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "extensions/extensions.hpp"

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

ExtensionContext::ExtensionContext(Extensions &registry, std::size_t index) :
	registry(registry), index(index) { }

void ExtensionContext::onStartup(Callback callback) {
	registry.extensions[index].startup.emplace_back(std::move(callback));
}

void ExtensionContext::onShutdown(Callback callback) {
	registry.extensions[index].shutdown.emplace_back(std::move(callback));
}

void ExtensionContext::onLuaInit(LuaCallback callback) {
	registry.extensions[index].luaInit.emplace_back(std::move(callback));
}

const std::string &ExtensionContext::name() const {
	return registry.extensions[index].name;
}

void ExtensionContext::addSubscriberRelease(void (*release)()) {
	if (std::ranges::find(registry.subscriberReleases, release) == registry.subscriberReleases.end()) {
		registry.subscriberReleases.emplace_back(release);
	}
}

void ExtensionContext::logHotSubscription(EventCallback_t event, std::string_view reason) const {
	g_logger().warn("[extensions] {} subscribes to the hot event {}: {}", name(), magic_enum::enum_name(event), reason);
}

void logNativeSubscriberError(EventCallback_t event, const char* what) {
	g_logger().error("[extensions] a subscriber of {} threw: {}", magic_enum::enum_name(event), what);
}

Extensions &Extensions::getInstance() {
	return inject<Extensions>();
}

void Extensions::add(std::string_view name, EntryPoint entryPoint) {
	extensions.emplace_back(Extension { .name = std::string(name) });
	ExtensionContext context(*this, extensions.size() - 1);
	entryPoint(context);
	g_logger().info("[extensions] loaded: {}", name);
}

void Extensions::runStartup() {
	if (started) {
		return;
	}
	started = true;
	// A throwing callback stops the startup: the extensions after it are not started (and get no onShutdown), and
	// the exception, renamed with the extension, goes to the caller, which fails the server start.
	// A callback may start the shutdown (Game::setGameState): runShutdown() then defers the release of the
	// callback lists to the end of this loop, and the loop stops.
	LifecycleGuard guard(*this);
	for (auto &extension : extensions) {
		if (stopped) {
			break;
		}
		extension.started = true;
		for (const auto &callback : extension.startup) {
			try {
				callback();
			} catch (const std::exception &e) {
				throw std::runtime_error(fmt::format("{}: onStartup threw: {}", extension.name, e.what()));
			} catch (...) {
				throw std::runtime_error(fmt::format("{}: onStartup threw an unknown exception", extension.name));
			}
			if (stopped) {
				break;
			}
		}
	}
}

Extensions::LifecycleGuard::LifecycleGuard(Extensions &registry) :
	registry(registry) {
	++registry.lifecycleDepth;
}

Extensions::LifecycleGuard::~LifecycleGuard() {
	if (--registry.lifecycleDepth == 0 && registry.releasePending) {
		registry.releasePending = false;
		registry.releaseCallbacks();
	}
}

void Extensions::releaseCallbacks() {
	for (auto &extension : extensions) {
		extension.startup.clear();
		extension.shutdown.clear();
		extension.luaInit.clear();
	}
}

void Extensions::runShutdown() {
	if (stopped) {
		return;
	}
	stopped = true;
	if (started) {
		// A throwing callback is logged and skipped: the other callbacks, the releases below and the
		// shutdown saves in Game::setGameState() must still run.
		for (const auto &extension : std::views::reverse(extensions)) {
			if (!extension.started) {
				continue;
			}
			for (const auto &callback : extension.shutdown) {
				try {
					callback();
				} catch (const std::exception &e) {
					g_logger().error("[extensions] {}: onShutdown threw: {}", extension.name, e.what());
				} catch (...) {
					g_logger().error("[extensions] {}: onShutdown threw an unknown exception", extension.name);
				}
			}
		}
	}
	// Called from inside an onStartup / onLuaInit callback: the running callback must not be destroyed.
	if (lifecycleDepth > 0) {
		releasePending = true;
	} else {
		releaseCallbacks();
	}
	for (const auto release : subscriberReleases) {
		release();
	}
	subscriberReleases.clear();
}

void Extensions::runLuaInit(lua_State* L) {
	LifecycleGuard guard(*this);
	for (const auto &extension : extensions) {
		for (const auto &callback : extension.luaInit) {
			if (stopped) {
				return;
			}
			callback(L);
		}
	}
}

bool Extensions::loadScripts(bool reload) {
	bool result = true;
	for (const auto &extension : extensions) {
		// A folder that cannot be read (permissions, broken link) fails this extension's scripts, not the start.
		try {
			if (!loadExtensionScripts(extension.name, reload)) {
				result = false;
			}
		} catch (const std::filesystem::filesystem_error &e) {
			g_logger().error("[extensions] {}: cannot read its scripts: {}", extension.name, e.what());
			result = false;
		}
	}
	return result;
}

bool Extensions::loadExtensionScripts(const std::string &name, bool reload) {
	const auto folder = "extensions/" + name + "/data/scripts";
	if (!std::filesystem::is_directory(std::filesystem::current_path() / folder)) {
		return true;
	}
	bool result = true;
	// data/scripts/lib first, recursively, as libraries; then every other subfolder. The subfolders are
	// loaded one by one so no file under lib/ (nested folders included) runs a second time. Scripts sit in
	// subfolders (talkactions/, actions/, ...); a file directly in data/scripts is not loaded.
	const auto libFolder = folder + "/lib";
	if (std::filesystem::is_directory(std::filesystem::current_path() / libFolder) && !g_scripts().loadScripts(libFolder, true, false)) {
		g_logger().error("[extensions] {}: failed to load scripts from {}", name, libFolder);
		result = false;
	}
	std::vector<std::string> subfolders;
	for (const auto &entry : std::filesystem::directory_iterator(std::filesystem::current_path() / folder)) {
		const auto entryName = entry.path().filename().string();
		if (entry.is_directory()) {
			if (entryName != "lib") {
				subfolders.emplace_back(entryName);
			}
		} else if (entry.path().extension() == ".lua") {
			g_logger().warn("[extensions] {}: {}/{} is not loaded: put scripts in a subfolder", name, folder, entryName);
		}
	}
	std::ranges::sort(subfolders);
	for (const auto &subfolder : subfolders) {
		const auto path = folder + "/" + subfolder;
		if (!g_scripts().loadScripts(path, false, reload)) {
			g_logger().error("[extensions] {}: failed to load scripts from {}", name, path);
			result = false;
		}
	}
	return result;
}

std::size_t Extensions::size() const {
	return extensions.size();
}

std::vector<std::string> Extensions::names() const {
	std::vector<std::string> result;
	result.reserve(extensions.size());
	for (const auto &extension : extensions) {
		result.emplace_back(extension.name);
	}
	return result;
}
