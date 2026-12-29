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
	#include <chrono>
	#include <cstdint>
	#include <filesystem>
	#include <memory>
	#include <optional>
	#include <string>
	#include <vector>
#endif

namespace gui {
	/** Where the window is, in pixels of the screen. While maximized, where it goes back to. */
	struct WindowPlacement {
		int left = 0;
		int top = 0;
		int width = 0;
		int height = 0;
		bool isMaximized = false;

		bool operator==(const WindowPlacement &) const = default;
	};

	/**
	 * Native window and renderer under Dear ImGui.
	 *
	 * Another platform needs its own implementation of this class, and of the other
	 * parts listed in docs/building/server-window.md. Create, use and destroy it on a
	 * single thread, with a Dear ImGui context active.
	 */
	class WindowBackend {
	public:
		WindowBackend();
		~WindowBackend();

		WindowBackend(const WindowBackend &) = delete;
		WindowBackend &operator=(const WindowBackend &) = delete;

		[[nodiscard]] static Language systemLanguage();

		/** Shows the file in the program that the operator uses for its type. */
		static void openFile(const std::filesystem::path &path);

		/** Canary symbol in that size, as rows of RGBA pixels from the top. It is the icon of the program. Empty if that is missing. */
		[[nodiscard]] static std::vector<uint8_t> loadSymbol(int size);

		/** 1 at 100%. Changes when the window moves to another monitor. */
		[[nodiscard]] float scale() const;

		/** Colors as 0xBBGGRR. Older Windows versions only follow the dark one, or none. */
		void setTitleBar(bool isDark, uint32_t background, uint32_t text);

		/** Opens in the given place, unless that is no longer on a screen. Returns the reason of the failure, or an empty string when the window is open. */
		[[nodiscard]] std::string open(const std::string &title, const std::optional<WindowPlacement> &placement);

		/** Of an open window. Being minimized does not count. */
		[[nodiscard]] WindowPlacement placement() const;

		/** Handles the pending window events, waiting for the first one up to the timeout. Returns whether there was any. */
		bool processEvents(std::chrono::milliseconds timeout);

		/** Returns true once for each time the operator tried to close the window. The window itself stays open. */
		[[nodiscard]] bool consumeCloseRequest();

		/** Starts a frame. Returns false when nothing of the window is on screen, so there is nothing to draw. */
		[[nodiscard]] bool beginFrame();

		/** Draws and shows the frame. */
		void endFrame();

		/** The graphics device went away and a new one could not be created. */
		[[nodiscard]] bool isLost() const;

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
