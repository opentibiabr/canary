/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/settings.hpp"

#include <gtest/gtest.h>

#include <algorithm>

TEST(GuiSettingsTest, RoundTripsEveryLanguage) {
	for (const auto language : { std::optional<gui::Language> {}, std::optional(gui::Language::English), std::optional(gui::Language::Portuguese) }) {
		const gui::Settings settings { .language = language, .askBeforeReload = false, .askBeforeClose = false, .followLog = false };
		EXPECT_EQ(settings, gui::parseSettings(gui::formatSettings(settings)));
	}
	EXPECT_EQ(gui::Settings {}, gui::parseSettings(gui::formatSettings({})));
}

TEST(GuiSettingsTest, RoundTripsEveryTheme) {
	for (const auto theme : { gui::Theme::Classic, gui::Theme::Modern }) {
		const gui::Settings settings { .theme = theme };
		EXPECT_EQ(settings, gui::parseSettings(gui::formatSettings(settings)));
	}
	EXPECT_EQ(gui::Theme::Classic, gui::parseSettings("theme=unknown\n").theme);
}

TEST(GuiSettingsTest, KeepsAskingWhenTheFileIsDamaged) {
	EXPECT_EQ(gui::Settings {}, gui::parseSettings("language=xx\naskBeforeReload=\nfalse\n\0garbage"));
	EXPECT_EQ(gui::Settings {}, gui::parseSettings(""));
}

TEST(GuiSettingsTest, ReadsWindowsLineBreaks) {
	EXPECT_EQ((gui::Settings { .language = gui::Language::Portuguese, .askBeforeReload = false }), gui::parseSettings("language=pt\r\naskBeforeReload=false\r\n"));
}

TEST(GuiSettingsTest, ReportsAPlaceThatCannotBeWritten) {
	EXPECT_FALSE(gui::saveSettings({}, {}));
}

TEST(GuiTranslationsTest, FormatsTakeTheSameArgumentsInEveryLanguage) {
	const auto countArguments = [](std::string_view text) {
		size_t count = 0;
		for (size_t position = 0; (position = text.find("{}", position)) != std::string_view::npos; position += 2) {
			++count;
		}
		return count;
	};
	for (size_t index = 0; index < static_cast<size_t>(gui::Text::Last); ++index) {
		const auto text = static_cast<gui::Text>(index);
		const std::string_view english = gui::translate(gui::Language::English, text);
		const std::string_view portuguese = gui::translate(gui::Language::Portuguese, text);
		EXPECT_EQ(countArguments(english), countArguments(portuguese)) << english;
		// A stray brace would throw when the text is formatted.
		EXPECT_EQ(countArguments(english) * 2, static_cast<size_t>(std::ranges::count_if(english, [](char character) { return character == '{' || character == '}'; }))) << english;
		EXPECT_EQ(countArguments(portuguese) * 2, static_cast<size_t>(std::ranges::count_if(portuguese, [](char character) { return character == '{' || character == '}'; }))) << portuguese;
	}
}

TEST(GuiTranslationsTest, AreUtf8WhateverTheCompilerCodePage) {
	EXPECT_STREQ("Op\xC3\xA7\xC3\xB5"
	             "es",
	             gui::translate(gui::Language::Portuguese, gui::Text::Settings));
}
