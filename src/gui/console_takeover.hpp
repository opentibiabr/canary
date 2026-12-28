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
	#include <memory>
	#include <thread>
#endif

namespace gui {
	class LogBuffer;

	/**
	 * Lets the server window replace the console that Windows opened just for the
	 * server, for example on a double click.
	 *
	 * A console shared with a terminal or a script, or an output redirected to a
	 * file, belongs to somebody else and is left alone.
	 */
	class ConsoleTakeover {
	public:
		explicit ConsoleTakeover(std::shared_ptr<LogBuffer> logs);
		/** Ends the capture. No other member may be running. */
		~ConsoleTakeover();

		ConsoleTakeover(const ConsoleTakeover &) = delete;
		ConsoleTakeover &operator=(const ConsoleTakeover &) = delete;

		/** Closes the console and sends the standard output, such as Lua print, to the log of the window. */
		void take();

		/** Opens a console again when the window is lost, so the server is never left without an interface. */
		void giveBack();

	private:
		std::shared_ptr<LogBuffer> logs;
		std::jthread reader;
		bool taken = false;
	};
}
