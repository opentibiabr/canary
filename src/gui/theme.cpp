/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/theme.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <initializer_list>
	#ifdef _WIN32
		#ifndef NOMINMAX
			#define NOMINMAX
		#endif
		#include <Windows.h>
	#endif
#endif

namespace gui {
	namespace {
		constexpr float InterfaceSize = 18.0F;

		constexpr ImVec4 rgb(uint32_t color, float alpha = 1.0F) {
			return { static_cast<float>(color >> 16 & 0xFF) / 255.0F, static_cast<float>(color >> 8 & 0xFF) / 255.0F, static_cast<float>(color & 0xFF) / 255.0F, alpha };
		}

		constexpr ImVec4 Transparent {};

		// In the order of Theme.
		constexpr std::array<Palette, static_cast<size_t>(Theme::Last)> Palettes { {
			{
				.isDark = true,
				.window = rgb(0x231C22),
				.bar = rgb(0x2E252C),
				.log = rgb(0x181317),
				.popup = rgb(0x30272E),
				.popupBorder = rgb(0x56464F),
				.line = rgb(0x3A2F37),
				.field = rgb(0x2B2229),
				.fieldHovered = rgb(0x3A2F37),
				.fieldActive = rgb(0x41353E),
				.scrollbar = rgb(0x5A4A55),
				.text = rgb(0xF3ECF0),
				.muted = rgb(0xB3A5AE),
				.accent = rgb(0xFFC93C),
				.onAccent = rgb(0x231C22),
				.online = rgb(0x74D69E),
				.warning = rgb(0xFFAA5E),
				.warningRow = rgb(0x2B201A),
				.error = rgb(0xFF858E),
				.errorRow = rgb(0x301A20),
				.onCritical = rgb(0xFFFFFF),
				.criticalRow = rgb(0xB4304A),
				.buttons = { {
					{ rgb(0x41353E), rgb(0x4E414A), rgb(0x5C4D57), rgb(0xF3ECF0) },
					{ Transparent, rgb(0x41353E), rgb(0x4E414A), rgb(0xB3A5AE) },
					{ Transparent, rgb(0x41353E), rgb(0x4E414A), rgb(0xF3ECF0) },
					{ rgb(0xFFC93C), rgb(0xFFD565), rgb(0xE8B22A), rgb(0x231C22) },
					{ rgb(0x54232F), rgb(0x6E2C3B), rgb(0x84364A), rgb(0xFFC4CA) },
					{ rgb(0xB4304A), rgb(0xC63C57), rgb(0x9C263E), rgb(0xFFFFFF) },
				} },
			},
			{
				.isDark = false,
				.window = rgb(0xFBF8F9),
				.bar = rgb(0xE9E1E4),
				.log = rgb(0xFFFFFF),
				.popup = rgb(0xFFFFFF),
				.popupBorder = rgb(0xC3B4BC),
				.line = rgb(0xD9CDD3),
				.field = rgb(0xF1EAED),
				.fieldHovered = rgb(0xE9E0E4),
				.fieldActive = rgb(0xE1D6DB),
				.scrollbar = rgb(0xC3B4BC),
				.text = rgb(0x2C2128),
				.muted = rgb(0x6B5A64),
				.accent = rgb(0xB3264A),
				.onAccent = rgb(0xFFFFFF),
				.online = rgb(0x1C6B41),
				.warning = rgb(0x8A4B00),
				.warningRow = rgb(0xFFF1DF),
				.error = rgb(0xB3202F),
				.errorRow = rgb(0xFFE8EA),
				.onCritical = rgb(0xFFFFFF),
				.criticalRow = rgb(0xB4304A),
				.buttons = { {
					{ rgb(0xD9CDD3), rgb(0xCDBFC6), rgb(0xC1B1B9), rgb(0x2C2128) },
					{ Transparent, rgb(0xDCD1D6), rgb(0xD0C3C9), rgb(0x2C2128) },
					{ Transparent, rgb(0xDCD1D6), rgb(0xD0C3C9), rgb(0x2C2128) },
					{ rgb(0xB3264A), rgb(0xC23759), rgb(0x9A1C3C), rgb(0xFFFFFF) },
					{ rgb(0xF6D3D9), rgb(0xF0BFC8), rgb(0xE8ABB7), rgb(0x8E1830) },
					{ rgb(0xB4304A), rgb(0xC63C57), rgb(0x9C263E), rgb(0xFFFFFF) },
				} },
			},
		} };

		const Palette* currentPalette = nullptr;
		Fonts currentFonts;

		/** Uses a font of the operating system, so none has to be shipped. Returns the first one that exists, or null. */
		ImFont* loadSystemFont([[maybe_unused]] std::initializer_list<const char*> fileNames) {
#ifdef _WIN32
			std::array<char, MAX_PATH> windowsDirectory {};
			if (GetWindowsDirectoryA(windowsDirectory.data(), static_cast<UINT>(windowsDirectory.size())) == 0) {
				return nullptr;
			}
			for (const auto* fileName : fileNames) {
				const auto path = std::filesystem::path(windowsDirectory.data()) / "Fonts" / fileName;
				std::error_code error;
				if (std::filesystem::is_regular_file(path, error)) {
					if (auto* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.string().c_str())) {
						return font;
					}
				}
			}
#endif
			return nullptr;
		}
	}

	void loadFonts() {
		// The first one is the font of the interface.
		auto* interfaceFont = loadSystemFont({ "segoeui.ttf" });
		if (!interfaceFont) {
			interfaceFont = ImGui::GetIO().Fonts->AddFontDefault();
		}
		const auto orInterface = [interfaceFont](ImFont* font) { return font ? font : interfaceFont; };
		currentFonts = {
			.semibold = orInterface(loadSystemFont({ "seguisb.ttf", "segoeuib.ttf" })),
			.monospace = orInterface(loadSystemFont({ "consola.ttf" })),
			// Windows 11, then Windows 10 and Server.
			.icons = loadSystemFont({ "SegoeIcons.ttf", "segmdl2.ttf" }),
		};
	}

	void applyTheme(Theme theme, float scale) {
		currentPalette = &Palettes[static_cast<size_t>(theme)];
		const auto &colors = *currentPalette;

		ImGuiStyle style;
		colors.isDark ? ImGui::StyleColorsDark(&style) : ImGui::StyleColorsLight(&style);
		style.WindowPadding = { 24.0F, 20.0F };
		style.FramePadding = { 11.0F, 6.0F };
		style.ItemSpacing = { 8.0F, 8.0F };
		style.CellPadding = { 8.0F, 5.0F };
		style.FrameRounding = 5.0F;
		style.ChildRounding = 7.0F;
		style.PopupRounding = 9.0F;
		style.ScrollbarRounding = 4.0F;
		style.ScrollbarSize = 12.0F;
		// Only dialogs show them: the main window covers everything.
		style.WindowRounding = style.PopupRounding;
		style.WindowBorderSize = 1.0F;
		style.ChildBorderSize = 0.0F;
		style.PopupBorderSize = 1.0F;
		style.ScaleAllSizes(scale);
		style.FontSizeBase = InterfaceSize;
		style.FontScaleDpi = scale;

		const auto &button = colors.buttons[static_cast<size_t>(Tone::Normal)];
		auto* entries = style.Colors;
		entries[ImGuiCol_Text] = colors.text;
		entries[ImGuiCol_TextDisabled] = colors.muted;
		entries[ImGuiCol_WindowBg] = colors.window;
		entries[ImGuiCol_ChildBg] = Transparent;
		entries[ImGuiCol_PopupBg] = colors.popup;
		entries[ImGuiCol_Border] = colors.popupBorder;
		entries[ImGuiCol_FrameBg] = colors.field;
		entries[ImGuiCol_FrameBgHovered] = colors.fieldHovered;
		entries[ImGuiCol_FrameBgActive] = colors.fieldActive;
		entries[ImGuiCol_Button] = entries[ImGuiCol_Header] = button.idle;
		entries[ImGuiCol_ButtonHovered] = entries[ImGuiCol_HeaderHovered] = button.hovered;
		entries[ImGuiCol_ButtonActive] = entries[ImGuiCol_HeaderActive] = button.active;
		entries[ImGuiCol_InputTextCursor] = entries[ImGuiCol_NavCursor] = colors.accent;
		entries[ImGuiCol_TextSelectedBg] = { colors.accent.x, colors.accent.y, colors.accent.z, 0.3F };
		entries[ImGuiCol_ScrollbarBg] = Transparent;
		entries[ImGuiCol_ScrollbarGrab] = colors.scrollbar;
		entries[ImGuiCol_ScrollbarGrabHovered] = entries[ImGuiCol_ScrollbarGrabActive] = colors.muted;
		entries[ImGuiCol_Separator] = entries[ImGuiCol_TableBorderLight] = entries[ImGuiCol_TableBorderStrong] = colors.line;
		entries[ImGuiCol_SeparatorHovered] = entries[ImGuiCol_SeparatorActive] = colors.accent;
		entries[ImGuiCol_TableHeaderBg] = Transparent;
		entries[ImGuiCol_ModalWindowDimBg] = rgb(0x0C080B, colors.isDark ? 0.62F : 0.35F);
		ImGui::GetStyle() = style;
	}

	bool isThemeApplied(Theme theme, float scale) {
		return currentPalette == &Palettes[static_cast<size_t>(theme)] && ImGui::GetStyle().FontScaleDpi == scale;
	}

	const Palette &palette() {
		return *currentPalette;
	}

	const Fonts &fonts() {
		return currentFonts;
	}

	float px(float value) {
		return value * ImGui::GetStyle().FontScaleDpi;
	}
}
