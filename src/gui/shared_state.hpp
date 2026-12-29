/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "gui/log_buffer.hpp"
#include "gui/server_actions.hpp"
#include "gui/server_snapshot.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <condition_variable>
	#include <memory>
	#include <mutex>
#endif

namespace gui {
	/** Everything the window thread and the server share. None of it refers to a game object. */
	struct SharedState {
		explicit SharedState(std::shared_ptr<LogBuffer> logs) :
			logs(std::move(logs)) { }

		std::shared_ptr<LogBuffer> logs;
		SnapshotBoard snapshots;
		ActionQueue actions;

		std::atomic_bool startupFailed = false;

		std::mutex mutex;
		std::condition_variable changed;
		/** The operator asked the server to end. Guarded by the mutex. */
		bool closeRequested = false;
		/** There is no window, either because it failed or because it was closed. Guarded by the mutex. */
		bool windowGone = false;

		void requestClose() {
			set(closeRequested);
		}
		void setWindowGone() {
			set(windowGone);
		}
		[[nodiscard]] bool isWindowGone() {
			std::scoped_lock lock(mutex);
			return windowGone;
		}

	private:
		void set(bool &flag) {
			{
				std::scoped_lock lock(mutex);
				flag = true;
			}
			changed.notify_all();
		}
	};
}
