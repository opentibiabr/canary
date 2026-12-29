/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "gui/settings.hpp"

#include <imgui.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
#endif

/** Colors, fonts and measures of the server window. Like the Dear ImGui style, only for the window thread. */
namespace gui {
	enum class Tone : uint8_t {
		Normal,
		/** No background until the mouse is over it. */
		Quiet,
		/** Quiet, with the main text color: actions of the side bar and tabs. */
		Plain,
		/** Main choice of a dialog. */
		Accent,
		/** Leads to a question that ends something. */
		Danger,
		/** Answers that question. */
		DangerConfirm,
		Last
	};

	struct ButtonColors {
		ImVec4 idle;
		ImVec4 hovered;
		ImVec4 active;
		ImVec4 text;
	};

	struct Palette {
		bool isDark;
		ImVec4 window;
		/** Header or side bar, and the title bar of the window. The normal buttons have to stand out on it. */
		ImVec4 bar;
		ImVec4 log;
		ImVec4 popup;
		ImVec4 popupBorder;
		ImVec4 line;
		ImVec4 field;
		ImVec4 fieldHovered;
		ImVec4 fieldActive;
		ImVec4 scrollbar;
		ImVec4 text;
		ImVec4 muted;
		ImVec4 accent;
		ImVec4 onAccent;
		ImVec4 online;
		ImVec4 warning;
		ImVec4 warningRow;
		ImVec4 error;
		ImVec4 errorRow;
		ImVec4 onCritical;
		ImVec4 criticalRow;
		/** In the order of Tone. */
		std::array<ButtonColors, static_cast<size_t>(Tone::Last)> buttons;
	};

	struct Fonts {
		ImFont* semibold = nullptr;
		ImFont* monospace = nullptr;
		/** Null when Windows does not have it: the buttons then show their text. */
		ImFont* icons = nullptr;
	};

	constexpr float HeadingSize = 24.0F;
	constexpr float SubheadingSize = 20.0F;
	constexpr float MonospaceSize = 14.0F;
	constexpr float IconSize = 15.0F;

	void loadFonts();
	/** Starts from the default style each time, so it can run again for another theme or scale. */
	void applyTheme(Theme theme, float scale);

	[[nodiscard]] bool isThemeApplied(Theme theme, float scale);

	/** Needs an applied theme. */
	[[nodiscard]] const Palette &palette();
	[[nodiscard]] const Fonts &fonts();
	/** Converts a measure at 100% to the scale of the monitor. */
	[[nodiscard]] float px(float value);
}
