/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/settings.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <charconv>
	#include <cstdlib>
	#include <fstream>
	#include <iterator>

	#include <fmt/format.h>
#endif

namespace gui {
	namespace {
		/** Reads "left,top,width,height,maximized". Empty if any part is missing or makes no sense. */
		std::optional<WindowPlacement> parsePlacement(std::string_view text) {
			constexpr int Limit = 100000;
			std::array<int, 5> values {};
			const auto* position = text.data();
			const auto* const end = position + text.size();
			for (size_t index = 0; index < values.size(); ++index) {
				if (index > 0 && (position == end || *position++ != ',')) {
					return std::nullopt;
				}
				const auto [next, error] = std::from_chars(position, end, values[index]);
				if (error != std::errc() || values[index] < -Limit || values[index] > Limit) {
					return std::nullopt;
				}
				position = next;
			}
			const auto [left, top, width, height, maximized] = values;
			if (position != end || width <= 0 || height <= 0 || (maximized != 0 && maximized != 1)) {
				return std::nullopt;
			}
			return WindowPlacement { left, top, width, height, maximized == 1 };
		}
	}

	Settings parseSettings(std::string_view text) {
		Settings settings;
		while (!text.empty()) {
			const auto end = text.find('\n');
			auto line = text.substr(0, end);
			text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
			if (line.ends_with('\r')) {
				line.remove_suffix(1);
			}

			if (line == "language=en") {
				settings.language = Language::English;
			} else if (line == "language=pt") {
				settings.language = Language::Portuguese;
			} else if (line == "theme=light") {
				settings.theme = Theme::Light;
			} else if (line == "layout=sidebar") {
				settings.layout = Layout::Sidebar;
			} else if (line == "askBeforeReload=false") {
				settings.askBeforeReload = false;
			} else if (line == "askBeforeClose=false") {
				settings.askBeforeClose = false;
			} else if (line == "followLog=false") {
				settings.followLog = false;
			} else if (constexpr std::string_view placement = "placement="; line.starts_with(placement)) {
				settings.placement = parsePlacement(line.substr(placement.size()));
			}
		}
		return settings;
	}

	std::string formatSettings(const Settings &settings) {
		const char* language = "auto";
		if (settings.language) {
			language = *settings.language == Language::Portuguese ? "pt" : "en";
		}
		auto text = fmt::format("language={}\ntheme={}\nlayout={}\naskBeforeReload={}\naskBeforeClose={}\nfollowLog={}\n", language, settings.theme == Theme::Light ? "light" : "dark", settings.layout == Layout::Sidebar ? "sidebar" : "panels", settings.askBeforeReload, settings.askBeforeClose, settings.followLog);
		if (settings.placement) {
			const auto &[left, top, width, height, isMaximized] = *settings.placement;
			text += fmt::format("placement={},{},{},{},{:d}\n", left, top, width, height, isMaximized);
		}
		return text;
	}

	Settings mergeChanges(Settings saved, const Settings &before, const Settings &after) {
		const auto merge = [&](auto... fields) {
			((before.*fields == after.*fields ? void() : void(saved.*fields = after.*fields)), ...);
		};
		merge(&Settings::language, &Settings::theme, &Settings::layout, &Settings::askBeforeReload, &Settings::askBeforeClose, &Settings::followLog, &Settings::placement);
		return saved;
	}

	std::filesystem::path getSettingsPath() {
#ifdef _WIN32
		std::array<wchar_t, 32768> directory {};
		size_t size = 0;
		if (_wgetenv_s(&size, directory.data(), directory.size(), L"LOCALAPPDATA") == 0 && size > 1) {
			return std::filesystem::path(directory.data()) / "Canary" / "server-window.ini";
		}
#endif
		return {};
	}

	Settings loadSettings(const std::filesystem::path &path) {
		std::ifstream file(path, std::ios::binary);
		return parseSettings(std::string(std::istreambuf_iterator<char>(file), {}));
	}

	bool saveSettings(const std::filesystem::path &path, const Settings &settings) {
		if (path.empty()) {
			return false;
		}
		std::error_code error;
		std::filesystem::create_directories(path.parent_path(), error);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << formatSettings(settings);
		file.close();
		return !file.fail();
	}
}
