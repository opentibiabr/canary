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

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <memory>
	#include <optional>
	#include <stop_token>
	#include <string>
#endif

struct ImFont;

namespace gui {
	struct ServerSnapshot;
	struct SharedState;

	/** Draws the server window. Lives on the window thread and only touches the shared state. */
	class ServerWindow {
	public:
		explicit ServerWindow(std::shared_ptr<SharedState> state);
		~ServerWindow();

		ServerWindow(const ServerWindow &) = delete;
		ServerWindow &operator=(const ServerWindow &) = delete;

		/** Runs until a stop is requested. Returns the reason when the window cannot be opened or is lost, or an empty string. */
		[[nodiscard]] std::string run(const std::stop_token &stopToken);

	private:
		struct Confirmation {
			std::string title;
			std::string message;
			std::string button;
			Action action;
		};

		[[nodiscard]] bool receiveUpdates();
		void handleCloseRequest();
		void send(Action action);
		void askConfirmation(std::string title, std::string message, std::string button, Action action);

		void draw();
		void drawStatus() const;
		void drawActions();
		void drawReloadMenu();
		void drawBroadcastPopup();
		void drawConfirmationPopup();
		void drawLog();
		void drawLogToolbar();
		void drawPlayers() const;

		[[nodiscard]] bool isServerRunning() const;

		std::shared_ptr<SharedState> state;
		std::shared_ptr<const ServerSnapshot> snapshot;
		LogHistory history;
		LogFilter filter;
		std::array<char, 128> searchText {};
		std::array<char, 256> broadcastText {};
		std::optional<Confirmation> confirmation;
		ImFont* monospaceFont = nullptr;
		bool openConfirmation = false;
		bool openBroadcast = false;
		bool shutdownRequested = false;
		bool followLog = true;
	};
}
