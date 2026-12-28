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
	#include <filesystem>
	#include <memory>
	#include <string>
#endif

namespace gui {
	/**
	 * Native window and renderer under Dear ImGui.
	 *
	 * This is the only platform-specific part of the server window: another platform
	 * needs one more source file that implements this class. Create, use and destroy
	 * it on a single thread, with a Dear ImGui context active.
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

		/** Returns the reason of the failure, or an empty string when the window is open. */
		[[nodiscard]] std::string open(const std::string &title);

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
