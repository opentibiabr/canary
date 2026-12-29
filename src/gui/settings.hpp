/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "gui/translations.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <optional>
	#include <string>
	#include <string_view>
#endif

namespace gui {
	/** Colors and arrangement of the window. */
	enum class Theme : uint8_t {
		/** Dark, with the log and the players side by side. */
		Classic,
		/** Light, with a side bar and the players in a tab. */
		Modern,
		Last
	};

	/** Preferences of whoever uses the window. They do not change the server. */
	struct Settings {
		/** Empty follows the language of the operating system. */
		std::optional<Language> language;
		Theme theme = Theme::Classic;
		bool askBeforeReload = true;
		bool askBeforeClose = true;
		bool followLog = true;

		bool operator==(const Settings &) const = default;
	};

	/** Ignores what it does not know, so a damaged or newer file never stops the window. */
	[[nodiscard]] Settings parseSettings(std::string_view text);
	[[nodiscard]] std::string formatSettings(const Settings &settings);

	/** File of the current user, outside the server folder. Empty when there is no place for it. */
	[[nodiscard]] std::filesystem::path getSettingsPath();
	[[nodiscard]] Settings loadSettings(const std::filesystem::path &path);
	[[nodiscard]] bool saveSettings(const std::filesystem::path &path, const Settings &settings);
}
