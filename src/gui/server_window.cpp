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
#include "gui/local_time.hpp"
#include "gui/log_sink.hpp"
#include "gui/shared_state.hpp"
#include "gui/window_backend.hpp"

#include <imgui.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cctype>
	#include <string>
	#include <string_view>
	#include <utility>

	#include <fmt/format.h>
	#include <magic_enum/magic_enum.hpp>
	#ifdef _WIN32
		#ifndef NOMINMAX
			#define NOMINMAX
		#endif
		#include <Windows.h>
	#endif
#endif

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
			Text label;
			const char* tag;
			ImVec4 color;
		};

		const LevelStyle &styleOf(LogLevel level) {
			static constexpr std::array<LevelStyle, static_cast<size_t>(LogLevel::Last)> styles { {
				{ Text::Debug, "debug", ColorMuted },
				{ Text::Info, "info", ColorGreen },
				{ Text::Warning, "warning", ColorYellow },
				{ Text::Error, "error", ColorRed },
				{ Text::Error, "critical", ColorMagenta },
			} };
			return styles[static_cast<size_t>(level)];
		}

		std::string formatTime(std::chrono::system_clock::time_point time) {
			const auto local = toLocalTime(time);
			return local ? fmt::format("{:02}:{:02}:{:02}", local->tm_hour, local->tm_min, local->tm_sec) : std::string("--:--:--");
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

		float checkboxWidth(const char* label) {
			return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
		}

		/** Keeps the next item in this line if it fits, or lets it start another one. */
		void sameLineIfFits(float width) {
			const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= right) {
				ImGui::SameLine();
			}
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
			colors[ImGuiCol_FrameBg] = rgb(0x3A414E);
			colors[ImGuiCol_FrameBgHovered] = rgb(0x465060);
			colors[ImGuiCol_FrameBgActive] = rgb(0x525D70);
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
		state(std::move(state)), snapshot(this->state->snapshots.latest()), history(LogHistoryCapacity),
		logFilePath(getLogFilePath()), settingsPath(getSettingsPath()), settings(loadSettings(settingsPath)) { }

	ServerWindow::~ServerWindow() = default;

	std::string ServerWindow::run(const std::stop_token &stopToken, const std::function<void()> &onOpen) {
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
		onOpen();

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
		// No setting skips this one: a slip on the X would disconnect everyone.
		askConfirmation(Text::ShutDown, format(Text::ShutDownQuestion, snapshot->players), { .type = ActionType::Shutdown });
	}

	void ServerWindow::send(Action action) {
		if (action.type == ActionType::Shutdown) {
			shutdownRequested = true;
			// Also covers a startup that fails before the dispatcher gets to the request.
			state->requestClose();
		}
		state->actions.push(std::move(action));
	}

	void ServerWindow::askConfirmation(Text title, std::string message, Action action, bool Settings::*setting) {
		if (setting && !(settings.*setting)) {
			send(std::move(action));
			return;
		}
		confirmation.emplace(title, std::move(message), std::move(action), setting);
		doNotAskAgain = false;
		openConfirmation = true;
	}

	const char* ServerWindow::tr(Text text) const {
		return translate(settings.language.value_or(systemLanguage), text);
	}

	template <typename... Args>
	std::string ServerWindow::format(Text text, const Args &... args) const {
		return fmt::format(fmt::runtime(tr(text)), args...);
	}

	void ServerWindow::changeSettings(const Settings &newSettings) {
		if (settings != newSettings) {
			settings = newSettings;
			areSettingsSaved = saveSettings(settingsPath, settings);
		}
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
		drawSettingsPopup();
		ImGui::End();
	}

	void ServerWindow::drawStatus() const {
		std::pair<const char*, ImVec4> status { tr(Text::Starting), ColorYellow };
		if (shutdownRequested || snapshot->status == ServerStatus::ShuttingDown) {
			status = { tr(Text::ShuttingDown), ColorYellow };
		} else if (state->startupFailed) {
			status = { tr(Text::FailedToStart), ColorRed };
		} else if (snapshot->status == ServerStatus::Online) {
			status = { tr(Text::Online), ColorGreen };
		} else if (snapshot->status == ServerStatus::Closed) {
			status = { tr(Text::Closed), ColorRed };
		} else if (snapshot->status == ServerStatus::Maintenance) {
			status = { tr(Text::Maintenance), ColorYellow };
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

		drawCounter(tr(Text::Uptime), formatUptime(snapshot->uptimeSeconds));
		drawCounter(tr(Text::Players), format(Text::PlayersValue, snapshot->players, snapshot->playersRecord));
		drawCounter(tr(Text::Monsters), std::to_string(snapshot->monsters));
		drawCounter("NPCs", std::to_string(snapshot->npcs));
	}

	void ServerWindow::drawActions() {
		const bool isClosed = snapshot->status != ServerStatus::Online;

		ImGui::BeginDisabled(!isServerRunning());
		if (ImGui::Button(tr(Text::Save))) {
			send({ .type = ActionType::Save });
		}
		ImGui::SameLine();
		drawReloadMenu();
		ImGui::SameLine();
		if (ImGui::Button(tr(Text::BroadcastMenu))) {
			openBroadcast = true;
		}
		ImGui::SameLine();
		if (isClosed) {
			if (ImGui::Button(tr(Text::OpenServer))) {
				send({ .type = ActionType::Open });
			}
		} else if (ImGui::Button(tr(Text::CloseServer))) {
			askConfirmation(Text::CloseServer, format(Text::CloseServerQuestion, snapshot->players), { .type = ActionType::Close }, &Settings::askBeforeClose);
		}
		ImGui::EndDisabled();

		const char* label = tr(state->startupFailed ? Text::Exit : Text::ShutDown);
		alignRight(buttonWidth(tr(Text::Settings)) + ImGui::GetStyle().ItemSpacing.x + buttonWidth(label));
		if (ImGui::Button(tr(Text::Settings))) {
			openSettings = true;
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(shutdownRequested || snapshot->status == ServerStatus::ShuttingDown);
		if (dangerButton(label)) {
			handleCloseRequest();
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawReloadMenu() {
		ImGui::BeginDisabled(!snapshot->reloadAllowed);
		if (ImGui::Button(tr(Text::ReloadMenu))) {
			ImGui::OpenPopup("##reload");
		}
		ImGui::EndDisabled();
		if (!snapshot->reloadAllowed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("%s", tr(Text::ReloadDisabled));
		}

		if (ImGui::BeginPopup("##reload")) {
			for (const auto type : magic_enum::enum_values<Reload_t>()) {
				if (type == Reload_t::RELOAD_TYPE_NONE || type == Reload_t::RELOAD_TYPE_LAST) {
					continue;
				}
				const auto name = reloadName(type);
				if (ImGui::Selectable(name.c_str())) {
					askConfirmation(Text::Reload, format(Text::ReloadQuestion, name), { .type = ActionType::Reload, .reloadType = type }, &Settings::askBeforeReload);
				}
			}
			ImGui::EndPopup();
		}
	}

	void ServerWindow::drawBroadcastPopup() {
		if (std::exchange(openBroadcast, false)) {
			ImGui::OpenPopup("###broadcast");
		}
		if (!beginCenteredPopup(fmt::format("{}###broadcast", tr(Text::Broadcast)).c_str())) {
			return;
		}

		textUnformatted(format(Text::BroadcastMessage, snapshot->players));
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0F);
		const bool submitted = ImGui::InputText("##message", broadcastText.data(), broadcastText.size(), ImGuiInputTextFlags_EnterReturnsTrue);

		const std::string_view text(broadcastText.data());
		const bool canSend = isServerRunning() && text.find_first_not_of(' ') != std::string_view::npos;
		ImGui::BeginDisabled(!canSend);
		const bool pressed = ImGui::Button(tr(Text::SendToAll));
		ImGui::EndDisabled();
		if (canSend && (submitted || pressed)) {
			send({ .type = ActionType::Broadcast, .text = std::string(text) });
			broadcastText.fill('\0');
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button(tr(Text::Cancel)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawConfirmationPopup() {
		if (std::exchange(openConfirmation, false)) {
			ImGui::OpenPopup("###confirmation");
		}
		if (!confirmation || !beginCenteredPopup(fmt::format("{}###confirmation", tr(confirmation->title)).c_str())) {
			return;
		}

		textUnformatted(confirmation->message);
		if (confirmation->setting) {
			ImGui::Spacing();
			ImGui::Checkbox(tr(Text::DoNotAskAgain), &doNotAskAgain);
		}
		ImGui::Spacing();
		if (dangerButton(tr(confirmation->title))) {
			if (confirmation->setting && doNotAskAgain) {
				auto newSettings = settings;
				newSettings.*confirmation->setting = false;
				changeSettings(newSettings);
			}
			send(std::move(confirmation->action));
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		// The harmless choice gets the focus, so that Enter alone never confirms.
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		if (ImGui::Button(tr(Text::Cancel)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawSettingsPopup() {
		if (std::exchange(openSettings, false)) {
			ImGui::OpenPopup("###settings");
		}
		if (!beginCenteredPopup(fmt::format("{}###settings", tr(Text::Settings)).c_str())) {
			return;
		}

		auto newSettings = settings;
		// Each language goes by its own name, so whoever picked the wrong one finds the way back.
		constexpr std::array languageNames { "English", "Português" };
		static_assert(languageNames.size() == static_cast<size_t>(Language::Last));
		textUnformatted(tr(Text::Language));
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0F);
		if (ImGui::BeginCombo("##language", settings.language ? languageNames[static_cast<size_t>(*settings.language)] : tr(Text::LanguageAutomatic))) {
			if (ImGui::Selectable(tr(Text::LanguageAutomatic), !settings.language)) {
				newSettings.language.reset();
			}
			for (size_t index = 0; index < languageNames.size(); ++index) {
				const auto language = static_cast<Language>(index);
				if (ImGui::Selectable(languageNames[index], settings.language == language)) {
					newSettings.language = language;
				}
			}
			ImGui::EndCombo();
		}

		ImGui::Spacing();
		ImGui::Checkbox(tr(Text::AskBeforeReload), &newSettings.askBeforeReload);
		ImGui::Checkbox(tr(Text::AskBeforeClose), &newSettings.askBeforeClose);
		coloredText(ColorMuted, tr(Text::ShutDownAlwaysAsks));
		changeSettings(newSettings);
		if (!areSettingsSaved) {
			coloredText(ColorYellow, tr(Text::SettingsNotSaved));
		}

		ImGui::Spacing();
		if (ImGui::Button(tr(Text::Done)) || (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape))) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawLogToolbar() {
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0F);
		if (ImGui::InputTextWithHint("##search", tr(Text::SearchLog), searchText.data(), searchText.size())) {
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
			sameLineIfFits(checkboxWidth(tr(style.label)));
			ImGui::PushStyleColor(ImGuiCol_Text, filter.levels[level] ? style.color : ColorMuted);
			ImGui::Checkbox(tr(style.label), &filter.levels[level]);
			ImGui::PopStyleColor();
		}
		filter.levels[static_cast<size_t>(LogLevel::Critical)] = filter.levels[static_cast<size_t>(LogLevel::Error)];
		history.setFilter(filter);

		sameLineIfFits(checkboxWidth(tr(Text::Follow)));
		ImGui::Checkbox(tr(Text::Follow), &followLog);
		sameLineIfFits(buttonWidth(tr(Text::Copy)));
		if (ImGui::Button(tr(Text::Copy))) {
			std::string text;
			for (const auto* entry : history.visible()) {
				text += fmt::format("[{}] [{}] {}\n", formatTime(entry->time), styleOf(entry->level).tag, entry->text);
			}
			ImGui::SetClipboardText(text.c_str());
		}
		sameLineIfFits(buttonWidth(tr(Text::Clear)));
		if (ImGui::Button(tr(Text::Clear))) {
			history.clear();
		}
		sameLineIfFits(buttonWidth(tr(Text::OpenLogFile)));
		ImGui::BeginDisabled(logFilePath.empty());
		if (ImGui::Button(tr(Text::OpenLogFile))) {
			WindowBackend::openFile(logFilePath);
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawLog() {
		if (ImGui::BeginChild("##log", ImGui::GetContentRegionAvail(), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_HorizontalScrollbar)) {
			// Scrolling up, by wheel or scroll bar, pauses the log. Going back to the end resumes it.
			const bool isAtEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
			// Holding the bar or clicking its track, which moves the log without a drag.
			const float scrollBarLeft = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize;
			const bool isUsingScrollBar = ImGui::IsWindowFocused() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left].x >= scrollBarLeft;
			const float wheel = ImGui::IsWindowHovered() ? ImGui::GetIO().MouseWheel : 0.0F;
			if (wheel > 0.0F || (isUsingScrollBar && !isAtEnd)) {
				followLog = false;
			} else if (isAtEnd && (wheel < 0.0F || isUsingScrollBar)) {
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
		ImGui::TableSetupColumn(tr(Text::Player), ImGuiTableColumnFlags_WidthStretch, 0.32F);
		ImGui::TableSetupColumn(tr(Text::Level), ImGuiTableColumnFlags_WidthStretch, 0.15F);
		ImGui::TableSetupColumn(tr(Text::Vocation), ImGuiTableColumnFlags_WidthStretch, 0.27F);
		ImGui::TableSetupColumn(tr(Text::Position), ImGuiTableColumnFlags_WidthStretch, 0.26F);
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
