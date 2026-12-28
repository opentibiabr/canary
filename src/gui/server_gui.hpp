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
	struct SharedState;

	/**
	 * Optional server window, open for as long as the object lives.
	 *
	 * Create it on the main thread once the dispatcher runs, and destroy it on the
	 * main thread after CanaryServer::shutdown(). The window runs on its own thread
	 * and only sees copies: snapshots and log lines come in, requests go out. If the
	 * window cannot be created the server carries on in the console.
	 */
	class ServerGui {
	public:
		ServerGui();
		~ServerGui();

		ServerGui(const ServerGui &) = delete;
		ServerGui &operator=(const ServerGui &) = delete;

		/**
		 * Keeps the window open after a failed startup until the operator closes it.
		 * Returns false at once when there is no window.
		 */
		[[nodiscard]] bool waitForClose() const;

	private:
		std::shared_ptr<SharedState> state;
		std::jthread windowThread;
	};
}
