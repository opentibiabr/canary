/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/server_window.hpp"

#include "core.hpp"
#include "gui/shared_state.hpp"
#include "gui/window_backend.hpp"

#include <imgui.h>

namespace gui {
	namespace {
		constexpr size_t LogHistoryCapacity = 10000;
		constexpr float FontSize = 16.0F;
		constexpr float MonospaceFontSize = 14.0F;
		constexpr auto PollInterval = std::chrono::milliseconds(100);
		constexpr auto ActivePollInterval = std::chrono::milliseconds(10);
		/** Frames drawn after an event, for Dear ImGui to settle hover, focus and layout. */
		constexpr int FramesAfterEvent = 4;

		constexpr ImVec4 rgb(uint32_t color, float alpha = 1.0F) {
			return { static_cast<float>(color >> 16 & 0xFF) / 255.0F, static_cast<float>(color >> 8 & 0xFF) / 255.0F, static_cast<float>(color & 0xFF) / 255.0F, alpha };
		}

		constexpr auto ColorText = rgb(0xE3E6EA);
		constexpr auto ColorMuted = rgb(0x949CA8);
		constexpr auto ColorGreen = rgb(0x5BC98A);
		constexpr auto ColorYellow = rgb(0xE6B450);
		constexpr auto ColorRed = rgb(0xF0716A);
		constexpr auto ColorMagenta = rgb(0xE58AE0);

		struct LevelStyle {
			const char* label;
			const char* tag;
			ImVec4 color;
		};

		const LevelStyle &styleOf(LogLevel level) {
			static constexpr std::array<LevelStyle, static_cast<size_t>(LogLevel::Last)> styles { {
				{ "Debug", "debug", ColorMuted },
				{ "Info", "info", ColorGreen },
				{ "Warning", "warning", ColorYellow },
				{ "Error", "error", ColorRed },
				{ "Critical", "critical", ColorMagenta },
			} };
			return styles[static_cast<size_t>(level)];
		}

		std::string formatTime(std::chrono::system_clock::time_point time) {
			const auto seconds = std::chrono::system_clock::to_time_t(time);
			std::tm local {};
#ifdef _WIN32
			localtime_s(&local, &seconds);
#else
			localtime_r(&seconds, &local);
#endif
			return fmt::format("{:02}:{:02}:{:02}", local.tm_hour, local.tm_min, local.tm_sec);
		}

		std::string reloadName(Reload_t type) {
			constexpr std::string_view prefix = "RELOAD_TYPE_";
			auto name = std::string(magic_enum::enum_name(type).substr(prefix.size()));
			std::ranges::transform(name.begin() + 1, name.end(), name.begin() + 1, [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
			return name;
		}

		void textUnformatted(std::string_view text) {
			ImGui::TextUnformatted(text.data(), text.data() + text.size());
		}

		void coloredText(const ImVec4 &color, std::string_view text) {
			ImGui::PushStyleColor(ImGuiCol_Text, color);
			textUnformatted(text);
			ImGui::PopStyleColor();
		}

		void drawCounter(const char* label, const std::string &value) {
			ImGui::SameLine(0.0F, ImGui::GetFontSize() * 1.75F);
			coloredText(ColorMuted, label);
			ImGui::SameLine(0.0F, ImGui::GetFontSize() * 0.4F);
			textUnformatted(value);
		}

		bool dangerButton(const char* label, const ImVec2 &size = {}) {
			ImGui::PushStyleColor(ImGuiCol_Button, rgb(0x7A2E2E));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgb(0x963838));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgb(0xAD4242));
			const bool pressed = ImGui::Button(label, size);
			ImGui::PopStyleColor(3);
			return pressed;
		}

		/** Places the next item so that it ends at the right edge. */
		void alignRight(float width) {
			ImGui::SameLine();
			ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width));
		}

		float buttonWidth(const char* label) {
			return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0F;
		}

		bool beginCenteredPopup(const char* name) {
			const auto* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));
			return ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
		}

		void applyStyle() {
			ImGui::StyleColorsDark();
			auto &style = ImGui::GetStyle();
			style.FontSizeBase = FontSize;
			style.WindowPadding = { 14.0F, 12.0F };
			style.FramePadding = { 10.0F, 5.0F };
			style.ItemSpacing = { 8.0F, 8.0F };
			style.CellPadding = { 8.0F, 3.0F };
			style.FrameRounding = 4.0F;
			style.ChildRounding = 4.0F;
			style.PopupRounding = 6.0F;
			style.WindowBorderSize = 0.0F;

			auto* colors = style.Colors;
			colors[ImGuiCol_Text] = ColorText;
			colors[ImGuiCol_TextDisabled] = ColorMuted;
			colors[ImGuiCol_WindowBg] = rgb(0x1B1E24);
			colors[ImGuiCol_ChildBg] = rgb(0x14161B);
			colors[ImGuiCol_PopupBg] = rgb(0x242831);
			colors[ImGuiCol_Border] = rgb(0x333843);
			colors[ImGuiCol_TitleBgActive] = rgb(0x2B303A);
			colors[ImGuiCol_FrameBg] = rgb(0x272C35);
			colors[ImGuiCol_FrameBgHovered] = rgb(0x313742);
			colors[ImGuiCol_FrameBgActive] = rgb(0x3A414E);
			colors[ImGuiCol_Button] = rgb(0x303641);
			colors[ImGuiCol_ButtonHovered] = rgb(0x3D4553);
			colors[ImGuiCol_ButtonActive] = rgb(0x4A5364);
			colors[ImGuiCol_Header] = rgb(0x313742);
			colors[ImGuiCol_HeaderHovered] = rgb(0x3D4553);
			colors[ImGuiCol_HeaderActive] = rgb(0x4A5364);
			colors[ImGuiCol_CheckMark] = ColorText;
			colors[ImGuiCol_TableHeaderBg] = rgb(0x22262E);
			colors[ImGuiCol_TableBorderLight] = rgb(0x2B303A);
			colors[ImGuiCol_TableBorderStrong] = rgb(0x333843);
			colors[ImGuiCol_TableRowBgAlt] = rgb(0xFFFFFF, 0.02F);
			colors[ImGuiCol_ModalWindowDimBg] = rgb(0x000000, 0.55F);
		}

		/** Uses a font of the operating system, so none has to be shipped. */
		ImFont* loadSystemFont(const char* fileName, float size) {
			auto* fonts = ImGui::GetIO().Fonts;
#ifdef _WIN32
			std::array<char, MAX_PATH> windowsDirectory {};
			if (GetWindowsDirectoryA(windowsDirectory.data(), static_cast<UINT>(windowsDirectory.size())) > 0) {
				const auto path = std::filesystem::path(windowsDirectory.data()) / "Fonts" / fileName;
				std::error_code error;
				if (std::filesystem::is_regular_file(path, error)) {
					if (auto* font = fonts->AddFontFromFileTTF(path.string().c_str(), size)) {
						return font;
					}
				}
			}
#endif
			return fonts->AddFontDefault();
		}

		/** Creates the context before the backend and destroys it after. */
		class ContextGuard {
		public:
			ContextGuard() {
				IMGUI_CHECKVERSION();
				ImGui::CreateContext();
			}
			~ContextGuard() {
				ImGui::DestroyContext();
			}
			ContextGuard(const ContextGuard &) = delete;
			ContextGuard &operator=(const ContextGuard &) = delete;
		};
	}

	ServerWindow::ServerWindow(std::shared_ptr<SharedState> state) :
		state(std::move(state)), snapshot(this->state->snapshots.latest()), history(LogHistoryCapacity) { }

	ServerWindow::~ServerWindow() = default;

	std::string ServerWindow::run(const std::stop_token &stopToken) {
		const ContextGuard context;
		auto &io = ImGui::GetIO();
		// The working directory is the server folder: leave no files there.
		io.IniFilename = nullptr;
		io.LogFilename = nullptr;
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		applyStyle();
		loadSystemFont("segoeui.ttf", FontSize);
		monospaceFont = loadSystemFont("consola.ttf", MonospaceFontSize);

		WindowBackend backend;
		if (auto failure = backend.open(fmt::format("Canary Server {}", SERVER_RELEASE_VERSION)); !failure.empty()) {
			return failure;
		}

		// Draws only after an event or an update, so an idle window costs almost nothing.
		int framesToDraw = FramesAfterEvent;
		while (!stopToken.stop_requested()) {
			if (backend.processEvents(framesToDraw > 0 ? ActivePollInterval : PollInterval)) {
				framesToDraw = FramesAfterEvent;
			}
			if (backend.consumeCloseRequest()) {
				handleCloseRequest();
				framesToDraw = FramesAfterEvent;
			}
			if (receiveUpdates()) {
				framesToDraw = std::max(framesToDraw, 2);
			}

			if (framesToDraw > 0) {
				--framesToDraw;
				if (backend.beginFrame()) {
					draw();
					backend.endFrame();
				}
			}
			if (backend.isLost()) {
				return "the graphics device was lost";
			}
		}
		return {};
	}

	bool ServerWindow::receiveUpdates() {
		auto batch = state->logs->drain();
		const bool hasLogs = !batch.entries.empty();
		history.append(std::move(batch));

		auto latest = state->snapshots.latest();
		const bool hasSnapshot = latest != snapshot;
		snapshot = std::move(latest);
		return hasLogs || hasSnapshot;
	}

	void ServerWindow::handleCloseRequest() {
		if (state->startupFailed) {
			// Nothing is running, so there is nothing to confirm.
			shutdownRequested = true;
			state->requestClose();
			return;
		}
		if (shutdownRequested || snapshot->status == ServerStatus::ShuttingDown) {
			return;
		}
		askConfirmation(
			"Shut down",
			fmt::format("Shut the server down?\n\n{} player(s) online will be disconnected.\nThe server is saved before it closes.", snapshot->players),
			"Shut down", { .type = ActionType::Shutdown }
		);
	}

	void ServerWindow::send(Action action) {
		if (action.type == ActionType::Shutdown) {
			shutdownRequested = true;
			// Also covers a startup that fails before the dispatcher gets to the request.
			state->requestClose();
		}
		state->actions.push(std::move(action));
	}

	void ServerWindow::askConfirmation(std::string title, std::string message, std::string button, Action action) {
		confirmation.emplace(std::move(title), std::move(message), std::move(button), std::move(action));
		openConfirmation = true;
	}

	bool ServerWindow::isServerRunning() const {
		if (shutdownRequested || state->startupFailed) {
			return false;
		}
		return snapshot->status == ServerStatus::Online || snapshot->status == ServerStatus::Closed || snapshot->status == ServerStatus::Maintenance;
	}

	void ServerWindow::draw() {
		const auto* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
		ImGui::Begin("##server", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

		drawStatus();
		drawActions();

		if (ImGui::BeginTable("##content", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV, ImGui::GetContentRegionAvail())) {
			ImGui::TableSetupColumn("Log", ImGuiTableColumnFlags_WidthStretch, 0.68F);
			ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch, 0.32F);
			ImGui::TableNextColumn();
			drawLogToolbar();
			drawLog();
			ImGui::TableNextColumn();
			drawPlayers();
			ImGui::EndTable();
		}

		drawBroadcastPopup();
		drawConfirmationPopup();
		ImGui::End();
	}

	void ServerWindow::drawStatus() const {
		std::pair<const char*, ImVec4> status { "Starting", ColorYellow };
		if (shutdownRequested || snapshot->status == ServerStatus::ShuttingDown) {
			status = { "Shutting down", ColorYellow };
		} else if (state->startupFailed) {
			status = { "Failed to start", ColorRed };
		} else if (snapshot->status == ServerStatus::Online) {
			status = { "Online", ColorGreen };
		} else if (snapshot->status == ServerStatus::Closed) {
			status = { "Closed", ColorRed };
		} else if (snapshot->status == ServerStatus::Maintenance) {
			status = { "Maintenance", ColorYellow };
		}

		const float radius = ImGui::GetFontSize() * 0.3F;
		const auto position = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddCircleFilled({ position.x + radius, position.y + ImGui::GetTextLineHeight() * 0.55F }, radius, ImGui::GetColorU32(status.second));
		ImGui::Dummy({ radius * 2.0F, ImGui::GetTextLineHeight() });
		ImGui::SameLine();
		coloredText(status.second, status.first);
		if (!snapshot->serverName.empty()) {
			ImGui::SameLine();
			textUnformatted(snapshot->serverName);
		}

		drawCounter("Uptime", formatUptime(snapshot->uptimeSeconds));
		drawCounter("Players", fmt::format("{} (record {})", snapshot->players, snapshot->playersRecord));
		drawCounter("Monsters", std::to_string(snapshot->monsters));
		drawCounter("NPCs", std::to_string(snapshot->npcs));
	}

	void ServerWindow::drawActions() {
		const bool isClosed = snapshot->status != ServerStatus::Online;

		ImGui::BeginDisabled(!isServerRunning());
		if (ImGui::Button("Save")) {
			send({ .type = ActionType::Save });
		}
		ImGui::SameLine();
		drawReloadMenu();
		ImGui::SameLine();
		if (ImGui::Button("Broadcast...")) {
			openBroadcast = true;
		}
		ImGui::SameLine();
		if (isClosed) {
			if (ImGui::Button("Open server")) {
				send({ .type = ActionType::Open });
			}
		} else if (ImGui::Button("Close server")) {
			askConfirmation(
				"Close server",
				fmt::format("Close the server to players?\n\n{} player(s) online will be disconnected, except staff.\nThe server keeps running and can be opened again.", snapshot->players),
				"Close server", { .type = ActionType::Close }
			);
		}
		ImGui::EndDisabled();

		const char* label = state->startupFailed ? "Exit" : "Shut down";
		alignRight(buttonWidth(label));
		ImGui::BeginDisabled(shutdownRequested || snapshot->status == ServerStatus::ShuttingDown);
		if (dangerButton(label)) {
			handleCloseRequest();
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawReloadMenu() {
		ImGui::BeginDisabled(!snapshot->reloadAllowed);
		if (ImGui::Button("Reload...")) {
			ImGui::OpenPopup("##reload");
		}
		ImGui::EndDisabled();
		if (!snapshot->reloadAllowed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("Set allowReload = true in config.lua to use it");
		}

		if (ImGui::BeginPopup("##reload")) {
			for (const auto type : magic_enum::enum_values<Reload_t>()) {
				if (type == Reload_t::RELOAD_TYPE_NONE || type == Reload_t::RELOAD_TYPE_LAST) {
					continue;
				}
				const auto name = reloadName(type);
				if (ImGui::Selectable(name.c_str())) {
					askConfirmation(
						"Reload",
						fmt::format("Reload {}?\n\nThe server is saved first and the game stops while it loads.", name),
						"Reload", { .type = ActionType::Reload, .reloadType = type }
					);
				}
			}
			ImGui::EndPopup();
		}
	}

	void ServerWindow::drawBroadcastPopup() {
		if (std::exchange(openBroadcast, false)) {
			ImGui::OpenPopup("Broadcast");
		}
		if (!beginCenteredPopup("Broadcast")) {
			return;
		}

		ImGui::Text("Message to the %zu player(s) online", snapshot->players);
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0F);
		const bool submitted = ImGui::InputText("##message", broadcastText.data(), broadcastText.size(), ImGuiInputTextFlags_EnterReturnsTrue);

		const std::string_view text(broadcastText.data());
		const bool canSend = isServerRunning() && text.find_first_not_of(' ') != std::string_view::npos;
		ImGui::BeginDisabled(!canSend);
		const bool pressed = ImGui::Button("Send to all");
		ImGui::EndDisabled();
		if (canSend && (submitted || pressed)) {
			send({ .type = ActionType::Broadcast, .text = std::string(text) });
			broadcastText.fill('\0');
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawConfirmationPopup() {
		if (std::exchange(openConfirmation, false)) {
			ImGui::OpenPopup("###confirmation");
		}
		if (!confirmation || !beginCenteredPopup(fmt::format("{}###confirmation", confirmation->title).c_str())) {
			return;
		}

		textUnformatted(confirmation->message);
		ImGui::Spacing();
		if (dangerButton(confirmation->button.c_str())) {
			send(std::move(confirmation->action));
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		// The harmless choice gets the focus, so that Enter alone never confirms.
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawLogToolbar() {
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0F);
		if (ImGui::InputTextWithHint("##search", "Search the log", searchText.data(), searchText.size())) {
			filter.search = searchText.data();
		}

#if defined(DEBUG_LOG)
		constexpr auto firstLevel = LogLevel::Debug;
#else
		constexpr auto firstLevel = LogLevel::Info;
#endif
		// Critical follows Error: they are the same question for who reads the log.
		for (auto level = static_cast<size_t>(firstLevel); level <= static_cast<size_t>(LogLevel::Error); ++level) {
			const auto &style = styleOf(static_cast<LogLevel>(level));
			ImGui::SameLine();
			ImGui::PushStyleColor(ImGuiCol_Text, filter.levels[level] ? style.color : ColorMuted);
			ImGui::Checkbox(style.label, &filter.levels[level]);
			ImGui::PopStyleColor();
		}
		filter.levels[static_cast<size_t>(LogLevel::Critical)] = filter.levels[static_cast<size_t>(LogLevel::Error)];
		history.setFilter(filter);

		ImGui::SameLine();
		ImGui::Checkbox("Follow", &followLog);
		ImGui::SameLine();
		if (ImGui::Button("Copy")) {
			std::string text;
			for (const auto* entry : history.visible()) {
				text += fmt::format("[{}] [{}] {}\n", formatTime(entry->time), styleOf(entry->level).tag, entry->text);
			}
			ImGui::SetClipboardText(text.c_str());
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear")) {
			history.clear();
		}
	}

	void ServerWindow::drawLog() {
		if (ImGui::BeginChild("##log", ImGui::GetContentRegionAvail(), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_HorizontalScrollbar)) {
			// Scrolling up, by wheel or scroll bar, pauses the log. Going back to the end resumes it.
			const bool isAtEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
			const bool isDragging = ImGui::IsWindowFocused() && ImGui::IsMouseDragging(ImGuiMouseButton_Left);
			const float wheel = ImGui::IsWindowHovered() ? ImGui::GetIO().MouseWheel : 0.0F;
			if (wheel > 0.0F || (isDragging && !isAtEnd)) {
				followLog = false;
			} else if (isAtEnd && (wheel < 0.0F || isDragging)) {
				followLog = true;
			}

			ImGui::PushFont(monospaceFont, MonospaceFontSize);
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 2.0F));
			const auto &entries = history.visible();
			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(entries.size()));
			while (clipper.Step()) {
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
					const auto &entry = *entries[static_cast<size_t>(row)];
					const auto &style = styleOf(entry.level);
					coloredText(ColorMuted, formatTime(entry.time));
					ImGui::SameLine();
					coloredText(style.color, fmt::format("{:<8}", style.tag));
					ImGui::SameLine();
					coloredText(entry.level == LogLevel::Info ? ColorText : style.color, entry.text);
				}
			}
			ImGui::PopStyleVar();
			ImGui::PopFont();

			if (followLog) {
				ImGui::SetScrollY(ImGui::GetScrollMaxY());
			}
		}
		ImGui::EndChild();
	}

	void ServerWindow::drawPlayers() const {
		const auto &players = snapshot->playerRows;
		constexpr auto flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable;
		if (!ImGui::BeginTable("##players", 4, flags, ImGui::GetContentRegionAvail())) {
			return;
		}

		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, 0.32F);
		ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthStretch, 0.15F);
		ImGui::TableSetupColumn("Vocation", ImGuiTableColumnFlags_WidthStretch, 0.27F);
		ImGui::TableSetupColumn("Position", ImGuiTableColumnFlags_WidthStretch, 0.26F);
		ImGui::TableHeadersRow();

		ImGuiListClipper clipper;
		clipper.Begin(static_cast<int>(players.size()));
		while (clipper.Step()) {
			for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
				const auto &player = players[static_cast<size_t>(row)];
				ImGui::TableNextColumn();
				textUnformatted(player.name);
				ImGui::TableNextColumn();
				ImGui::Text("%u", player.level);
				ImGui::TableNextColumn();
				textUnformatted(player.vocation);
				ImGui::TableNextColumn();
				ImGui::Text("%u, %u, %u", player.x, player.y, static_cast<unsigned>(player.z));
			}
		}
		ImGui::EndTable();
	}
}
