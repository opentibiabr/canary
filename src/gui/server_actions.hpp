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
	#include <cstdint>
	#include <deque>
	#include <mutex>
	#include <string>
#endif

// Uses uint8_t without including it.
#include "game/functions/game_reload.hpp"

namespace gui {
	enum class ActionType : uint8_t {
		Save,
		Reload,
		Open,
		Close,
		Broadcast,
		Shutdown
	};

	enum class ActionResult : uint8_t {
		/** The status of the server already shows what happened. */
		NotReported,
		Started,
		Done,
		Failed,
		/** Of a save, or of the one before a reload, which goes on without it. */
		SaveFailed
	};

	struct Action {
		ActionType type = ActionType::Save;
		Reload_t reloadType = Reload_t::RELOAD_TYPE_NONE;
		std::string text;
	};

	/**
	 * Requests made in the window, waiting for the dispatcher.
	 *
	 * The window thread must not call Dispatcher::addEvent: the dispatcher keeps one
	 * queue per pool thread plus the main thread and picks it by thread id, so a
	 * thread of any other origin can index past the end. The dispatcher collects
	 * the requests from here instead.
	 */
	class ActionQueue {
	public:
		void push(Action action);
		[[nodiscard]] std::deque<Action> drain();
		/** Puts back what could not run yet, ahead of what arrived in the meantime. */
		void restore(std::deque<Action> pending);

	private:
		std::mutex mutex;
		std::deque<Action> actions;
	};

	/** Dispatcher thread only. */
	ActionResult executeAction(const Action &action);
}
