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
#include "gui/log_selection.hpp"
#include "gui/server_actions.hpp"
#include "gui/settings.hpp"
#include "gui/window_backend.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <chrono>
	#include <functional>
	#include <memory>
	#include <optional>
	#include <stop_token>
	#include <string>
#endif

struct ImVec4;

namespace gui {
	struct ActionReport;
	struct Palette;
	struct ServerSnapshot;
	struct SharedState;

	/** Draws the server window. Lives on the window thread and only touches the shared state. */
	class ServerWindow {
	public:
		explicit ServerWindow(std::shared_ptr<SharedState> state);
		~ServerWindow();

		ServerWindow(const ServerWindow &) = delete;
		ServerWindow &operator=(const ServerWindow &) = delete;

		/** Calls onOpen once the window is open and runs until a stop is requested. Returns the reason when the window cannot be opened or is lost, or an empty string. */
		[[nodiscard]] std::string run(const std::stop_token &stopToken, const std::function<void()> &onOpen);

	private:
		struct Confirmation {
			Text title;
			std::string message;
			Action action;
			/** Turned off by "Don't ask again". Null when the question cannot be skipped. */
			bool Settings::*setting;
		};

		/** Takes the place of the server status for a moment. */
		struct Notice {
			std::string text;
			bool isFailure;
			std::chrono::steady_clock::time_point end;
		};

		[[nodiscard]] bool receiveUpdates();
		void showReport(const ActionReport &report);
		void handleCloseRequest();
		void send(Action action);
		void askConfirmation(Text title, std::string message, Action action, bool Settings::*setting = nullptr);
		void changeSettings(const Settings &newSettings);
		void rememberPlacement(const WindowBackend &backend);

		[[nodiscard]] const char* tr(Text text) const;
		template <typename... Args>
		[[nodiscard]] std::string format(Text text, const Args &... args) const;

		void draw();
		void drawPanels();
		void drawSidebar();
		void drawIdentity(float symbolSize, float right) const;
		void drawStateLine() const;
		void drawTabs();
		[[nodiscard]] bool actionButton(Text label, const char* icon, bool isDanger = false) const;
		void nextAction() const;
		void drawServerActions();
		void drawWindowActions();
		void drawReloadMenu();
		void drawBroadcastPopup();
		void drawConfirmationPopup();
		void drawSettingsPopup();
		void drawLog();
		void drawLogToolbar();
		void drawLogLines();
		void updateFollowLog();
		void updateLogSelection();
		void drawLogMenu();
		void selectWholeLog();
		/** Copies the selection, or every line shown when nothing is selected. */
		void copyLog() const;
		[[nodiscard]] bool isFollowingLog() const;
		void drawLogEntry(const LogEntry &entry) const;
		void drawPlayers() const;

		struct StatusStyle {
			Text label;
			ImVec4 Palette::*color;
		};
		[[nodiscard]] StatusStyle statusStyle() const;
		[[nodiscard]] bool isServerRunning() const;

		std::shared_ptr<SharedState> state;
		std::shared_ptr<const ServerSnapshot> snapshot;
		LogHistory history;
		LogFilter filter;
		/** While it has something, the log does not move. */
		LogSelection selection;
		const std::filesystem::path logFilePath;
		const std::filesystem::path settingsPath;
		const Language systemLanguage = WindowBackend::systemLanguage();
		Settings settings;
		/** Without the changes that could not be saved, so that the next save includes them. */
		Settings savedSettings = settings;
		std::array<char, 128> searchText {};
		std::array<char, 256> broadcastText {};
		std::optional<Confirmation> confirmation;
		std::optional<Notice> notice;
		/** Measured in the last frame, to place them at the right edge. */
		float actionsWidth = 0.0F;
		bool showPlayers = false;
		bool openConfirmation = false;
		bool openBroadcast = false;
		bool openSettings = false;
		bool doNotAskAgain = false;
		bool areSettingsSaved = true;
		bool shutdownRequested = false;
		/** The operator scrolled up. Unlike turning off Follow, it is not a preference. */
		bool isLogPaused = false;
		/** The mouse button that began a selection is still down. */
		bool isSelectingLog = false;
		/** From the last frame of the log, to keep the same lines in view when older ones are dropped. */
		float logScroll = 0.0F;
		float logRowHeight = 0.0F;
		size_t droppedLogRows = 0;
	};
}
