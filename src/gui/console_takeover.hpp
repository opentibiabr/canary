/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <thread>
#endif

namespace gui {
	/**
	 * Completes what cmake/server_window.manifest starts: with it, a double click opens
	 * the server without a console and without a standard output.
	 *
	 * Call it first in main, before anything prints. It does nothing when there is a
	 * console or an output, as with a terminal, a script or an older Windows.
	 */
	void prepareConsole(bool needsConsole);

	/**
	 * Lets the server window replace the console that Windows opened just for the
	 * server, for example on a double click.
	 *
	 * A console shared with a terminal or a script, or an output redirected to a
	 * file, belongs to somebody else and is left alone.
	 */
	class ConsoleTakeover {
	public:
		ConsoleTakeover() = default;
		/** Ends the capture. No other member may be running. */
		~ConsoleTakeover();

		ConsoleTakeover(const ConsoleTakeover &) = delete;
		ConsoleTakeover &operator=(const ConsoleTakeover &) = delete;

		/** Closes the console, if there is one, and sends the standard output, such as Lua print, to the log of the window and to its file. */
		void take();

		/** Opens a console when the window is lost or never opened, so the server is never left without an interface. */
		void giveBack();

	private:
		std::jthread reader;
		// Open on NUL since the start, so that releasing the pipe never needs a new descriptor.
		int discard = -1;
		bool taken = false;
	};
}
