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
#include "gui/widgets.hpp"
#include "gui/window_backend.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cctype>
	#include <span>
	#include <string>
	#include <string_view>
	#include <utility>

	#include <fmt/format.h>
	#include <magic_enum/magic_enum.hpp>
#endif

namespace gui {
	namespace {
		constexpr size_t LogHistoryCapacity = 10000;
		constexpr auto PollInterval = std::chrono::milliseconds(100);
		constexpr auto ActivePollInterval = std::chrono::milliseconds(10);
		/** Frames drawn after an event, for Dear ImGui to settle hover, focus and layout. */
		constexpr int FramesAfterEvent = 4;
		constexpr auto NoticeDuration = std::chrono::seconds(6);
		constexpr auto FailureNoticeDuration = std::chrono::seconds(20);

		namespace Icon {
			// Characters of the icon fonts of Windows, in UTF-8.
			constexpr auto Search = "\xEE\x9C\xA1";
			constexpr auto Copy = "\xEE\xA3\x88";
			constexpr auto Clear = "\xEE\x9D\x8D";
			constexpr auto OpenFile = "\xEE\xA3\xA5";
			constexpr auto Settings = "\xEE\x9C\x93";
			constexpr auto Save = "\xEE\x9D\x8E";
			constexpr auto Reload = "\xEE\x9C\xAC";
			constexpr auto Broadcast = "\xEE\x9E\x89";
			constexpr auto Lock = "\xEE\x9C\xAE";
			constexpr auto Unlock = "\xEE\x9E\x85";
			constexpr auto Power = "\xEE\x9F\xA8";
		}

		struct LevelStyle {
			Text label;
			const char* tag;
			Shape shape;
			ImVec4 Palette::*color;
			/** Null leaves the row as the rest of the log. */
			ImVec4 Palette::*row;
		};

		const LevelStyle &styleOf(LogLevel level) {
			static constexpr std::array<LevelStyle, static_cast<size_t>(LogLevel::Last)> styles { {
				{ Text::Debug, "debug", Shape::Circle, &Palette::muted, nullptr },
				{ Text::Info, "info", Shape::Circle, &Palette::text, nullptr },
				{ Text::Warning, "warning", Shape::Triangle, &Palette::warning, &Palette::warningRow },
				{ Text::Error, "error", Shape::Diamond, &Palette::error, &Palette::errorRow },
				{ Text::Error, "critical", Shape::Diamond, &Palette::onCritical, &Palette::criticalRow },
			} };
			return styles[static_cast<size_t>(level)];
		}

		std::string formatTime(std::chrono::system_clock::time_point time) {
			const auto local = toLocalTime(time);
			return local ? fmt::format("{:02}:{:02}:{:02}", local->tm_hour, local->tm_min, local->tm_sec) : std::string("--:--:--");
		}

		std::string formatLine(const LogEntry &entry) {
			return fmt::format("[{}] [{}] {}\n", formatTime(entry.time), styleOf(entry.level).tag, entry.text);
		}

		constexpr float LogIndent = 4.0F;
		constexpr float LogMarkerWidth = 14.0F;

		/** From the start of a log line to its text, after the time and the marker. */
		float logTextStart(const LogEntry &entry) {
			return px(LogIndent) + ImGui::CalcTextSize(formatTime(entry.time).c_str()).x + px(LogMarkerWidth) + ImGui::GetStyle().ItemSpacing.x * 2.0F;
		}

		std::string reloadName(Reload_t type) {
			constexpr std::string_view prefix = "RELOAD_TYPE_";
			auto name = std::string(magic_enum::enum_name(type).substr(prefix.size()));
			std::ranges::transform(name.begin() + 1, name.end(), name.begin() + 1, [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
			return name;
		}

		/** Centered question or form, with the title as a heading. */
		bool beginDialog(const char* name, bool &open, std::string_view title) {
			if (std::exchange(open, false)) {
				ImGui::OpenPopup(name);
			}
			const auto* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
			ImGui::SetNextWindowSizeConstraints({ px(440.0F), 0.0F }, viewport->WorkSize);
			if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
				return false;
			}
			ImGui::PushFont(fonts().semibold, HeadingSize);
			textUnformatted(title);
			ImGui::PopFont();
			return true;
		}

		/** Leaves the dialog without doing anything, like Escape does. */
		void dismissButton(const char* label) {
			if (button({ .label = label }) || (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape))) {
				ImGui::CloseCurrentPopup();
			}
		}

		/** The action and the way out of it, at the bottom right. Returns whether the action was chosen. */
		bool dialogButtons(const ButtonSpec &action, const char* cancel, bool isEnabled, bool focusCancel) {
			ImGui::Spacing();
			alignRight(buttonWidth(action) + ImGui::GetStyle().ItemSpacing.x + buttonWidth({ .label = cancel }));
			ImGui::BeginDisabled(!isEnabled);
			const bool pressed = button(action);
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (focusCancel && ImGui::IsWindowAppearing()) {
				ImGui::SetKeyboardFocusHere();
			}
			dismissButton(cancel);
			return pressed;
		}

		/** Returns the option that was picked now, if any. */
		std::optional<size_t> choice(const char* label, std::span<const char* const> options, size_t current, float width) {
			std::optional<size_t> picked;
			// Keeps the box under its label when the choice is not at the left edge.
			ImGui::BeginGroup();
			textUnformatted(label);
			ImGui::PushID(label);
			ImGui::SetNextItemWidth(px(width));
			if (ImGui::BeginCombo("##choice", options[current])) {
				for (size_t index = 0; index < options.size(); ++index) {
					if (ImGui::Selectable(options[index], index == current)) {
						picked = index;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();
			ImGui::EndGroup();
			return picked;
		}

		/** Keeps the style and the title bar in step with the theme and the monitor. */
		void updateTheme(WindowBackend &backend, Theme theme) {
			if (isThemeApplied(theme, backend.scale())) {
				return;
			}
			applyTheme(theme, backend.scale());
			const auto toColor = [](const ImVec4 &color) { return ImGui::ColorConvertFloat4ToU32(color) & 0xFFFFFF; };
			backend.setTitleBar(palette().isDark, toColor(palette().bar), toColor(palette().text));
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
		loadFonts();

		WindowBackend backend;
		if (auto failure = backend.open(fmt::format("Canary Server {}", SERVER_RELEASE_VERSION), settings.placement); !failure.empty()) {
			return failure;
		}
		loadSymbol(backend.scale());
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

			isSelectingLog = isSelectingLog && ImGui::IsMouseDown(ImGuiMouseButton_Left);
			if (isSelectingLog) {
				// The log keeps scrolling while the mouse is held still outside it.
				framesToDraw = std::max(framesToDraw, 2);
			}

			if (framesToDraw > 0) {
				--framesToDraw;
				updateTheme(backend, settings.theme);
				if (backend.beginFrame()) {
					draw();
					backend.endFrame();
				}
			}
			if (backend.isLost()) {
				return "the graphics device was lost";
			}
			if (framesToDraw == 0) {
				// The window settled. Not only at the end, which a crash would skip.
				rememberPlacement(backend);
			}
		}
		rememberPlacement(backend);
		return {};
	}

	bool ServerWindow::receiveUpdates() {
		auto batch = state->logs->drain();
		const bool hasLogs = !batch.entries.empty();
		droppedLogRows += history.append(std::move(batch));

		auto latest = state->snapshots.latest();
		const bool hasSnapshot = latest != snapshot;
		snapshot = std::move(latest);

		const auto report = state->takeReport();
		if (report) {
			showReport(*report);
		}
		const bool hasExpired = notice && std::chrono::steady_clock::now() >= notice->end;
		if (hasExpired) {
			notice.reset();
		}
		return hasLogs || hasSnapshot || report || hasExpired;
	}

	void ServerWindow::showReport(const ActionReport &report) {
		const bool isFailure = report.result == ActionResult::Failed || report.result == ActionResult::SaveFailed;
		auto text = Text::MessageSent;
		if (report.result == ActionResult::SaveFailed) {
			text = Text::SaveFailed;
		} else if (report.type == ActionType::Save) {
			text = report.result == ActionResult::Started ? Text::SaveStarted : Text::Saved;
		} else if (report.type == ActionType::Reload) {
			text = isFailure ? Text::ReloadFailed : Text::Reloaded;
		}
		notice.emplace(format(text, formatTime(std::chrono::system_clock::now())), isFailure, std::chrono::steady_clock::now() + (isFailure ? FailureNoticeDuration : NoticeDuration));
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
			areSettingsSaved = saveSettings(settingsPath, mergeChanges(loadSettings(settingsPath), savedSettings, settings));
			if (areSettingsSaved) {
				savedSettings = settings;
			}
		}
	}

	void ServerWindow::rememberPlacement(const WindowBackend &backend) {
		auto newSettings = settings;
		newSettings.placement = backend.placement();
		changeSettings(newSettings);
	}

	bool ServerWindow::isServerRunning() const {
		if (shutdownRequested || state->startupFailed) {
			return false;
		}
		return snapshot->status == ServerStatus::Online || snapshot->status == ServerStatus::Closed || snapshot->status == ServerStatus::Maintenance;
	}

	ServerWindow::StatusStyle ServerWindow::statusStyle() const {
		if (shutdownRequested || snapshot->status == ServerStatus::ShuttingDown) {
			return { Text::ShuttingDown, &Palette::warning };
		}
		if (state->startupFailed) {
			return { Text::FailedToStart, &Palette::error };
		}
		switch (snapshot->status) {
			case ServerStatus::Online:
				return { Text::Online, &Palette::online };
			case ServerStatus::Closed:
				return { Text::Closed, &Palette::error };
			case ServerStatus::Maintenance:
				return { Text::Maintenance, &Palette::warning };
			default:
				return { Text::Starting, &Palette::warning };
		}
	}

	void ServerWindow::draw() {
		const auto* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2());
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
		ImGui::Begin("##server", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar(3);

		// A layout only arranges the same pieces.
		if (settings.layout == Layout::Sidebar) {
			drawSidebar();
		} else {
			drawPanels();
		}

		drawBroadcastPopup();
		drawConfirmationPopup();
		drawSettingsPopup();
		ImGui::End();
	}

	void ServerWindow::drawPanels() {
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0F));
		const float headerHeight = px(64.0F);
		beginPanel("##header", { 0.0F, headerHeight }, palette().bar, { px(12.0F), px(10.0F) });
		const float actionsLeft = ImGui::GetWindowWidth() - px(12.0F) - actionsWidth;
		drawIdentity(SmallSymbol, ImGui::GetWindowPos().x + actionsLeft - px(12.0F));
		ImGui::SetCursorPos({ actionsLeft, (headerHeight - ImGui::GetFrameHeight()) / 2.0F });
		ImGui::BeginGroup();
		drawServerActions();
		ImGui::SameLine(0.0F, px(16.0F));
		drawWindowActions();
		ImGui::EndGroup();
		actionsWidth = ImGui::GetItemRectSize().x;
		ImGui::EndChild();
		drawStateLine();
		ImGui::PopStyleVar();

		beginPanel("##body", {}, palette().window, { px(12.0F), px(10.0F) });
		if (state->startupFailed) {
			// Nobody is online, and the errors need the space.
			drawLog();
		} else if (ImGui::BeginTable("##content", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_NoPadOuterX, ImGui::GetContentRegionAvail())) {
			ImGui::TableSetupColumn("Log", ImGuiTableColumnFlags_WidthStretch, 0.68F);
			ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch, 0.32F);
			// The panels already have their margins.
			ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(ImGui::GetStyle().CellPadding.x, 0.0F));
			ImGui::TableNextColumn();
			ImGui::PopStyleVar();
			drawLog();
			ImGui::TableNextColumn();
			drawPlayers();
			ImGui::EndTable();
		}
		ImGui::EndChild();
	}

	void ServerWindow::drawSidebar() {
		beginPanel("##rail", { px(216.0F), 0.0F }, palette().bar, { px(8.0F), px(12.0F) });
		const bool isShort = ImGui::GetWindowHeight() < px(500.0F);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8.0F), px(isShort ? 2.0F : 4.0F)));
		const float right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - px(12.0F);
		ImGui::Indent(px(8.0F));
		drawIdentity(isShort ? SmallSymbol : LargeSymbol, right);
		ImGui::Unindent(px(8.0F));

		const auto drawCounter = [right, this](Text label, const std::string &value) {
			ImGui::Indent(px(8.0F));
			coloredText(palette().muted, tr(label));
			ImGui::SameLine();
			ImGui::SetCursorScreenPos({ right - ImGui::CalcTextSize(value.c_str()).x - px(4.0F), ImGui::GetCursorScreenPos().y });
			textUnformatted(value);
			ImGui::Unindent(px(8.0F));
		};
		const auto drawDivider = [isShort] {
			ImGui::Dummy({ 0.0F, px(isShort ? 1.0F : 6.0F) });
			ImGui::Separator();
			ImGui::Dummy({ 0.0F, px(isShort ? 1.0F : 6.0F) });
		};
		drawDivider();
		drawCounter(Text::Uptime, formatUptime(snapshot->uptimeSeconds));
		drawCounter(Text::Players, format(Text::PlayersValue, snapshot->players, snapshot->playersRecord));
		drawCounter(Text::Monsters, std::to_string(snapshot->monsters));
		drawCounter(Text::Npcs, std::to_string(snapshot->npcs));
		drawDivider();
		drawServerActions();
		// The last two stay at the bottom.
		const float height = ImGui::GetFrameHeight() * 2.0F + ImGui::GetStyle().ItemSpacing.y;
		ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - height));
		drawWindowActions();
		ImGui::PopStyleVar();
		ImGui::EndChild();

		ImGui::SameLine(0.0F, 0.0F);
		beginPanel("##main", {}, palette().window, { px(12.0F), px(9.0F) });
		drawTabs();
		if (showPlayers && !state->startupFailed) {
			ImGui::Separator();
			drawPlayers();
		} else {
			drawLogToolbar();
			ImGui::Separator();
			drawLogLines();
		}
		ImGui::EndChild();
	}

	void ServerWindow::drawTabs() {
		const bool isShowingPlayers = showPlayers && !state->startupFailed;
		const auto drawTab = [this, isShowingPlayers](const char* label, bool isPlayers) {
			if (button({ .label = label, .id = isPlayers ? "players" : "log", .tone = Tone::Plain })) {
				showPlayers = isPlayers;
			}
			if (isShowingPlayers == isPlayers) {
				const auto corner = ImGui::GetItemRectMax();
				ImGui::GetWindowDrawList()->AddRectFilled({ ImGui::GetItemRectMin().x, corner.y }, { corner.x, corner.y + px(3.0F) }, ImGui::GetColorU32(palette().accent));
			}
		};
		drawTab(tr(Text::Log), false);
		if (state->startupFailed) {
			// Nobody is online, and the errors are in the log.
			return;
		}
		ImGui::SameLine();
		drawTab(fmt::format("{} {}", tr(Text::Players), snapshot->players).c_str(), true);
	}

	void ServerWindow::drawIdentity(float symbolSize, float right) const {
		const bool isBeside = symbolSize == SmallSymbol;
		const auto status = statusStyle();
		const auto &color = palette().*status.color;

		drawSymbol(symbolSize, status.label == Text::Online);
		if (isBeside) {
			ImGui::SameLine(0.0F, px(12.0F));
		}
		ImGui::BeginGroup();
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8.0F), 0.0F));
		const bool hasFailed = status.label == Text::FailedToStart;
		ImGui::PushFont(fonts().semibold, HeadingSize);
		clippedText(hasFailed ? color : palette().text, hasFailed ? tr(status.label) : std::string_view(snapshot->serverName.empty() ? "Canary" : snapshot->serverName), right);
		ImGui::PopFont();
		if (hasFailed) {
			if (isBeside) {
				clippedText(palette().muted, tr(Text::FailedToStartHint), right);
			} else {
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + right - ImGui::GetCursorScreenPos().x);
				coloredText(palette().muted, tr(Text::FailedToStartHint));
				ImGui::PopTextWrapPos();
			}
		} else {
			const auto position = ImGui::GetCursorScreenPos();
			drawMarker({ .shape = Shape::Circle, .color = color }, { position.x + px(5.0F), position.y + ImGui::GetTextLineHeight() * 0.55F });
			ImGui::Dummy({ px(9.0F), ImGui::GetTextLineHeight() });
			ImGui::SameLine();
			if (notice && isServerRunning()) {
				clippedText(notice->isFailure ? palette().error : palette().text, notice->text, right);
			} else {
				coloredText(color, tr(status.label));
			}
			if (settings.layout == Layout::Panels) {
				ImGui::SameLine(0.0F, px(14.0F));
				clippedText(palette().muted, fmt::format("{} {}", tr(Text::Uptime), formatUptime(snapshot->uptimeSeconds)), right);
			}
		}
		ImGui::PopStyleVar();
		ImGui::EndGroup();
	}

	void ServerWindow::drawStateLine() const {
		const auto status = statusStyle();
		const auto start = ImGui::GetCursorScreenPos();
		const ImVec2 size { ImGui::GetContentRegionAvail().x, px(2.0F) };
		auto* drawList = ImGui::GetWindowDrawList();
		if (status.label == Text::Online) {
			// The gradient of the symbol.
			constexpr auto left = IM_COL32(0xFF, 0xD0, 0x00, 0xFF);
			constexpr auto middle = IM_COL32(0xFF, 0x98, 0x44, 0xFF);
			constexpr auto right = IM_COL32(0xFF, 0x41, 0x6D, 0xFF);
			const float center = start.x + size.x * 0.45F;
			drawList->AddRectFilledMultiColor(start, { center, start.y + size.y }, left, middle, middle, left);
			drawList->AddRectFilledMultiColor({ center, start.y }, { start.x + size.x, start.y + size.y }, middle, right, right, middle);
		} else {
			drawList->AddRectFilled(start, { start.x + size.x, start.y + size.y }, ImGui::GetColorU32(palette().*status.color));
		}
		ImGui::Dummy(size);
	}

	bool ServerWindow::actionButton(Text label, const char* icon, bool isDanger) const {
		// The side bar has one action per line, and the header has them side by side.
		const bool isSidebar = settings.layout == Layout::Sidebar;
		return button({
			.label = tr(label),
			.icon = isSidebar || label == Text::Settings ? icon : nullptr,
			.tone = isDanger ? Tone::Danger : (isSidebar ? Tone::Plain : Tone::Normal),
			.isIconOnly = !isSidebar && label == Text::Settings,
			.fillsLine = isSidebar,
		});
	}

	void ServerWindow::nextAction() const {
		if (settings.layout == Layout::Panels) {
			ImGui::SameLine();
		}
	}

	void ServerWindow::drawServerActions() {
		ImGui::BeginDisabled(!isServerRunning());
		if (actionButton(Text::Save, Icon::Save)) {
			send({ .type = ActionType::Save });
		}
		nextAction();
		drawReloadMenu();
		nextAction();
		if (actionButton(Text::BroadcastMenu, Icon::Broadcast)) {
			openBroadcast = true;
		}
		nextAction();
		if (snapshot->status != ServerStatus::Online) {
			if (actionButton(Text::OpenServer, Icon::Unlock)) {
				send({ .type = ActionType::Open });
			}
		} else if (actionButton(Text::CloseServer, Icon::Lock)) {
			askConfirmation(Text::CloseServer, format(Text::CloseServerQuestion, snapshot->players), { .type = ActionType::Close }, &Settings::askBeforeClose);
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawWindowActions() {
		if (actionButton(Text::Settings, Icon::Settings)) {
			openSettings = true;
		}
		nextAction();
		ImGui::BeginDisabled(shutdownRequested || snapshot->status == ServerStatus::ShuttingDown);
		// After a failed start nothing is running, so there is no danger.
		const bool pressed = state->startupFailed ? actionButton(Text::Exit, Icon::Power) : actionButton(Text::ShutDown, Icon::Power, true);
		if (pressed) {
			handleCloseRequest();
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawReloadMenu() {
		ImGui::BeginDisabled(!snapshot->reloadAllowed);
		if (actionButton(Text::ReloadMenu, Icon::Reload)) {
			ImGui::OpenPopup("##reload");
		}
		ImGui::EndDisabled();
		if (isServerRunning() && !snapshot->reloadAllowed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("%s", tr(Text::ReloadDisabled));
		}

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12.0F), px(10.0F)));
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
		ImGui::PopStyleVar();
	}

	void ServerWindow::drawBroadcastPopup() {
		if (!beginDialog("##broadcast", openBroadcast, tr(Text::Broadcast))) {
			return;
		}

		textUnformatted(format(Text::BroadcastMessage, snapshot->players));
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(px(504.0F));
		const bool submitted = ImGui::InputText("##message", broadcastText.data(), broadcastText.size(), ImGuiInputTextFlags_EnterReturnsTrue);

		const std::string_view text(broadcastText.data());
		const bool canSend = isServerRunning() && text.find_first_not_of(' ') != std::string_view::npos;
		const bool pressed = dialogButtons({ .label = tr(Text::SendToAll), .tone = Tone::Accent }, tr(Text::Cancel), canSend, false);
		if (canSend && (submitted || pressed)) {
			send({ .type = ActionType::Broadcast, .text = std::string(text) });
			broadcastText.fill('\0');
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawConfirmationPopup() {
		if (!confirmation) {
			return;
		}
		// The question is the title, and what happens then comes after an empty line.
		constexpr std::string_view separator = "\n\n";
		const std::string_view message(confirmation->message);
		const auto end = message.find(separator);
		if (!beginDialog("##confirmation", openConfirmation, message.substr(0, end))) {
			return;
		}

		if (end != std::string_view::npos) {
			textUnformatted(message.substr(end + separator.size()));
		}
		if (confirmation->setting) {
			ImGui::Spacing();
			toggle(tr(Text::DoNotAskAgain), doNotAskAgain);
		}
		const auto tone = confirmation->action.type == ActionType::Reload ? Tone::Accent : Tone::DangerConfirm;
		// The harmless choice gets the focus, so that Enter alone never confirms.
		if (dialogButtons({ .label = tr(confirmation->title), .tone = tone }, tr(Text::Cancel), true, true)) {
			if (confirmation->setting && doNotAskAgain) {
				auto newSettings = settings;
				newSettings.*confirmation->setting = false;
				changeSettings(newSettings);
			}
			send(std::move(confirmation->action));
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::drawSettingsPopup() {
		if (!beginDialog("##settings", openSettings, tr(Text::Settings))) {
			return;
		}

		auto newSettings = settings;
		// Side by side, so that the dialog fits in the smallest window.
		constexpr float HalfWidth = 190.0F;
		constexpr float HalfGap = 8.0F;
		const auto start = ImGui::GetCursorScreenPos();
		const std::array themes { tr(Text::ThemeDark), tr(Text::ThemeLight) };
		static_assert(themes.size() == static_cast<size_t>(Theme::Last));
		if (const auto picked = choice(tr(Text::Theme), themes, static_cast<size_t>(settings.theme), HalfWidth)) {
			newSettings.theme = static_cast<Theme>(*picked);
		}
		// SameLine would lower the label to the text of the box beside it.
		ImGui::SetCursorScreenPos({ start.x + px(HalfWidth + HalfGap), start.y });
		const std::array layouts { tr(Text::LayoutPanels), tr(Text::LayoutSidebar) };
		static_assert(layouts.size() == static_cast<size_t>(Layout::Last));
		if (const auto picked = choice(tr(Text::Layout), layouts, static_cast<size_t>(settings.layout), HalfWidth)) {
			newSettings.layout = static_cast<Layout>(*picked);
		}

		// Each language goes by its own name, so whoever picked the wrong one finds the way back.
		const std::array languages { tr(Text::LanguageAutomatic), "English", "Português" };
		static_assert(languages.size() == static_cast<size_t>(Language::Last) + 1);
		if (const auto picked = choice(tr(Text::Language), languages, settings.language ? static_cast<size_t>(*settings.language) + 1 : 0, HalfWidth * 2.0F + HalfGap)) {
			newSettings.language = *picked == 0 ? std::nullopt : std::optional(static_cast<Language>(*picked - 1));
		}

		ImGui::Spacing();
		toggle(tr(Text::AskBeforeReload), newSettings.askBeforeReload);
		toggle(tr(Text::AskBeforeClose), newSettings.askBeforeClose);
		coloredText(palette().muted, tr(Text::ShutDownAlwaysAsks));
		changeSettings(newSettings);
		if (!areSettingsSaved) {
			coloredText(palette().warning, tr(Text::SettingsNotSaved));
		}

		ImGui::Spacing();
		alignRight(buttonWidth({ .label = tr(Text::Done) }));
		dismissButton(tr(Text::Done));
		ImGui::EndPopup();
	}

	void ServerWindow::drawLog() {
		beginPanel("##logpanel", {}, palette().log, { px(8.0F), px(8.0F) }, ImGui::GetStyle().ChildRounding);
		drawLogToolbar();
		ImGui::Separator();
		drawLogLines();
		ImGui::EndChild();
	}

	void ServerWindow::drawLogToolbar() {
		if (settings.layout == Layout::Sidebar) {
			sameLineIfFits(px(190.0F));
		}
		searchField(tr(Text::SearchLog), Icon::Search, searchText.data(), searchText.size(), px(ImGui::GetWindowWidth() < px(620.0F) ? 140.0F : 190.0F));
		filter.search = searchText.data();

#if defined(DEBUG_LOG)
		constexpr auto firstLevel = LogLevel::Debug;
#else
		constexpr auto firstLevel = LogLevel::Info;
#endif
		// Critical follows Error: they are the same question for who reads the log.
		for (auto level = static_cast<size_t>(firstLevel); level <= static_cast<size_t>(LogLevel::Error); ++level) {
			const auto &style = styleOf(static_cast<LogLevel>(level));
			bool &isShown = filter.levels[level];
			const ButtonSpec chip {
				.label = tr(style.label),
				.tone = isShown ? Tone::Normal : Tone::Quiet,
				.marker = Marker { .shape = style.shape, .color = style.row ? palette().*style.color : palette().muted, .isFilled = isShown },
			};
			sameLineIfFits(buttonWidth(chip));
			if (button(chip)) {
				isShown = !isShown;
			}
		}
		filter.levels[static_cast<size_t>(LogLevel::Critical)] = filter.levels[static_cast<size_t>(LogLevel::Error)];
		if (filter != history.getFilter()) {
			selection.clear();
			history.setFilter(filter);
		}

		sameLineIfFits(toggleWidth(tr(Text::Follow)));
		const bool wasFollowing = isFollowingLog();
		bool isFollowing = wasFollowing;
		toggle(tr(Text::Follow), isFollowing);
		ImGui::SetItemTooltip("%s", tr(Text::FollowHint));
		if (isFollowing != wasFollowing) {
			auto newSettings = settings;
			newSettings.followLog = isFollowing;
			changeSettings(newSettings);
			isLogPaused = false;
			selection.clear();
		}

		const auto tool = [this](Text label, const char* icon) {
			return ButtonSpec { .label = tr(label), .icon = icon, .tone = Tone::Quiet, .isIconOnly = true };
		};
		const auto copy = tool(Text::Copy, Icon::Copy);
		const auto clear = tool(Text::Clear, Icon::Clear);
		const auto openFile = tool(Text::OpenLogFile, Icon::OpenFile);
		const float toolsWidth = buttonWidth(copy) + buttonWidth(clear) + buttonWidth(openFile) + ImGui::GetStyle().ItemSpacing.x * 2.0F;
		if (sameLineIfFits(toolsWidth)) {
			alignRight(toolsWidth);
		}
		if (button(copy)) {
			copyLog();
		}
		ImGui::SameLine();
		if (button(clear)) {
			history.clear();
			selection.clear();
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(logFilePath.empty());
		if (button(openFile)) {
			WindowBackend::openFile(logFilePath);
		}
		ImGui::EndDisabled();
	}

	void ServerWindow::drawLogLines() {
		if (const auto dropped = std::exchange(droppedLogRows, 0); dropped > 0 && !isFollowingLog()) {
			ImGui::SetNextWindowScroll({ -1.0F, std::max(logScroll - static_cast<float>(dropped) * logRowHeight, 0.0F) });
		}
		if (ImGui::BeginChild("##log", ImGui::GetContentRegionAvail(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
			updateFollowLog();
			ImGui::PushFont(fonts().monospace, MonospaceSize);
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8.0F), px(2.0F)));
			const auto &entries = history.visible();
			if (entries.empty() && history.size() > 0) {
				coloredText(palette().muted, tr(Text::NoMatchingLines));
			}
			ImGuiListClipper clipper;
			logScroll = ImGui::GetScrollY();
			logRowHeight = ImGui::GetTextLineHeightWithSpacing();
			updateLogSelection();
			clipper.Begin(static_cast<int>(entries.size()));
			while (clipper.Step()) {
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
					drawLogEntry(*entries[static_cast<size_t>(row)]);
				}
			}
			ImGui::PopStyleVar();
			ImGui::PopFont();
			drawLogMenu();

			if (isFollowingLog()) {
				ImGui::SetScrollY(ImGui::GetScrollMaxY());
			}
		}
		ImGui::EndChild();
	}

	void ServerWindow::updateFollowLog() {
		// Scrolling up, by wheel, scroll bar or keyboard, pauses the log. Going back to the end resumes it.
		const auto isAnyPressed = [](std::initializer_list<ImGuiKey> keys) {
			return ImGui::IsWindowFocused() && std::ranges::any_of(keys, [](ImGuiKey key) { return ImGui::IsKeyPressed(key); });
		};
		const bool isAtEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
		// Holding the bar or clicking its track, which moves the log without a drag.
		const auto start = ImGui::GetWindowPos();
		const ImVec2 end { start.x + ImGui::GetWindowWidth(), start.y + ImGui::GetWindowHeight() };
		const auto clicked = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left];
		const bool hasClickedBar = clicked.x >= end.x - ImGui::GetStyle().ScrollbarSize && clicked.x < end.x && clicked.y >= start.y && clicked.y < end.y;
		const bool isUsingScrollBar = hasClickedBar && ImGui::IsWindowFocused() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
		const float wheel = ImGui::IsWindowHovered() ? ImGui::GetIO().MouseWheel : 0.0F;
		const bool canScroll = ImGui::GetScrollMaxY() > 0.0F;
		if (canScroll && (wheel > 0.0F || (isUsingScrollBar && !isAtEnd) || isAnyPressed({ ImGuiKey_PageUp, ImGuiKey_UpArrow, ImGuiKey_Home }))) {
			isLogPaused = true;
		} else if (isAtEnd && (wheel < 0.0F || isUsingScrollBar || isAnyPressed({ ImGuiKey_PageDown, ImGuiKey_DownArrow, ImGuiKey_End }))) {
			isLogPaused = false;
		}
	}

	bool ServerWindow::isFollowingLog() const {
		return settings.followLog && !isLogPaused && selection.isEmpty();
	}

	void ServerWindow::updateLogSelection() {
		const auto &entries = history.visible();
		if (entries.empty() || selection.lastLine() < entries.front()->id) {
			// The history dropped what was selected.
			selection.clear();
		}
		if (entries.empty()) {
			return;
		}

		const auto &io = ImGui::GetIO();
		const auto mouse = io.MousePos;
		const auto origin = ImGui::GetCursorScreenPos();
		const auto start = ImGui::GetWindowPos();
		const float scrollBar = ImGui::GetStyle().ScrollbarSize;
		const ImVec2 end {
			start.x + ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0F ? scrollBar : 0.0F),
			start.y + ImGui::GetWindowHeight() - (ImGui::GetScrollMaxX() > 0.0F ? scrollBar : 0.0F)
		};
		const float row = (std::clamp(mouse.y, start.y, std::max(start.y, end.y - 1.0F)) - origin.y) / ImGui::GetTextLineHeightWithSpacing();
		const auto &entry = *entries[std::min(static_cast<size_t>(std::max(row, 0.0F)), entries.size() - 1)];
		const auto position = [&] {
			const bool isBelowTheText = row >= static_cast<float>(entries.size());
			return LogPosition { entry.id, isBelowTheText ? entry.text.size() : offsetAt(entry.text, mouse.x - origin.x - logTextStart(entry)) };
		};

		if (ImGui::IsWindowHovered() && mouse.x < end.x && mouse.y < end.y) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				selection.selectWord(position(), entry.text);
			} else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				isSelectingLog = true;
				if (!io.KeyShift || !selection.hasStart()) {
					selection.start(position());
				}
				selection.extend(position());
			}
		}

		if (isSelectingLog && ImGui::IsMousePosValid() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
			selection.extend(position());
			// Beyond an edge, the farther the mouse is, the faster the log scrolls.
			const auto beyond = [](float value, float low, float high) { return std::min(value - low, 0.0F) + std::max(value - high, 0.0F); };
			const float speed = io.DeltaTime * 10.0F;
			if (const float distance = beyond(mouse.x, start.x, end.x); distance != 0.0F) {
				ImGui::SetScrollX(std::max(ImGui::GetScrollX() + distance * speed, 0.0F));
			}
			if (const float distance = beyond(mouse.y, start.y, end.y); distance != 0.0F) {
				ImGui::SetScrollY(std::max(ImGui::GetScrollY() + distance * speed, 0.0F));
			}
		}

		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_A)) {
			selectWholeLog();
		}
		// From the whole window, unless a text field uses it.
		if (!selection.isEmpty() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C, ImGuiInputFlags_RouteGlobal)) {
			copyLog();
		}
	}

	void ServerWindow::drawLogMenu() {
		if (!ImGui::BeginPopupContextWindow("##logmenu", ImGuiPopupFlags_MouseButtonRight)) {
			return;
		}
		if (ImGui::MenuItem(tr(Text::Copy), "Ctrl+C", false, !selection.isEmpty())) {
			copyLog();
		}
		if (ImGui::MenuItem(tr(Text::SelectAll), "Ctrl+A", false, !history.visible().empty())) {
			selectWholeLog();
		}
		ImGui::EndPopup();
	}

	void ServerWindow::selectWholeLog() {
		const auto &entries = history.visible();
		if (!entries.empty()) {
			selection.start({ entries.front()->id, 0 });
			selection.extend({ entries.back()->id, entries.back()->text.size() });
		}
	}

	void ServerWindow::copyLog() const {
		std::string text;
		for (const auto* entry : history.visible()) {
			if (selection.isEmpty() || (selection.hasWholeLines() && selection.contains(*entry))) {
				text += formatLine(*entry);
			} else if (selection.contains(*entry)) {
				const auto [first, last] = selection.rangeIn(*entry);
				text = entry->text.substr(first, last - first);
			}
		}
		ImGui::SetClipboardText(text.c_str());
	}

	void ServerWindow::drawLogEntry(const LogEntry &entry) const {
		const auto &style = styleOf(entry.level);
		const auto &color = palette().*style.color;
		const float height = ImGui::GetTextLineHeightWithSpacing();
		if (style.row) {
			const ImVec2 start { ImGui::GetWindowPos().x, ImGui::GetCursorScreenPos().y - px(1.0F) };
			ImGui::GetWindowDrawList()->AddRectFilled(start, { start.x + ImGui::GetWindowWidth(), start.y + height }, ImGui::GetColorU32(palette().*style.row));
		}

		if (selection.contains(entry)) {
			const auto origin = ImGui::GetCursorScreenPos();
			ImVec2 start { ImGui::GetWindowPos().x, origin.y - px(1.0F) };
			ImVec2 end { start.x + ImGui::GetWindowWidth(), start.y + height };
			if (!selection.hasWholeLines()) {
				const auto [first, last] = selection.rangeIn(entry);
				const auto* text = entry.text.data();
				start.x = origin.x + logTextStart(entry) + ImGui::CalcTextSize(text, text + first).x;
				end.x = start.x + ImGui::CalcTextSize(text + first, text + last).x;
			}
			ImGui::GetWindowDrawList()->AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_TextSelectedBg));
		}

		ImGui::Indent(px(LogIndent));
		coloredText(entry.level == LogLevel::Critical ? color : palette().muted, formatTime(entry.time));
		ImGui::Unindent(px(LogIndent));
		ImGui::SameLine();
		const auto position = ImGui::GetCursorScreenPos();
		ImGui::Dummy({ px(LogMarkerWidth), ImGui::GetTextLineHeight() });
		if (style.row) {
			drawMarker({ .shape = style.shape, .color = color }, { position.x + px(6.0F), position.y + ImGui::GetTextLineHeight() / 2.0F });
			ImGui::SetItemTooltip("%s", style.tag);
		}
		ImGui::SameLine();
		coloredText(color, entry.text);
	}

	void ServerWindow::drawPlayers() const {
		const bool hasTotals = settings.layout == Layout::Panels;
		if (hasTotals) {
			ImGui::Dummy({ 0.0F, px(4.0F) });
			ImGui::PushFont(fonts().semibold, SubheadingSize);
			textUnformatted(tr(Text::Players));
			ImGui::PopFont();
			ImGui::SameLine();
			coloredText(palette().muted, format(Text::PlayersValue, snapshot->players, snapshot->playersRecord));
		}

		const auto &players = snapshot->playerRows;
		constexpr auto flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_Resizable;
		const float footerHeight = hasTotals ? ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y : 0.0F;
		if (ImGui::BeginTable("##players", 4, flags, { 0.0F, ImGui::GetContentRegionAvail().y - footerHeight })) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn(tr(Text::Player), ImGuiTableColumnFlags_WidthStretch, 0.31F);
			ImGui::TableSetupColumn(tr(Text::Level), ImGuiTableColumnFlags_WidthStretch, 0.16F);
			ImGui::TableSetupColumn(tr(Text::Vocation), ImGuiTableColumnFlags_WidthStretch, 0.24F);
			ImGui::TableSetupColumn(tr(Text::Position), ImGuiTableColumnFlags_WidthStretch, 0.29F);
			ImGui::PushStyleColor(ImGuiCol_Text, palette().muted);
			ImGui::TableHeadersRow();
			ImGui::PopStyleColor();

			const auto drawCell = [](const ImVec4 &color, std::string_view text) {
				ImGui::TableNextColumn();
				clippedText(color, text, ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x);
			};
			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(players.size()));
			while (clipper.Step()) {
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
					const auto &player = players[static_cast<size_t>(row)];
					drawCell(palette().text, player.name);
					drawCell(palette().text, std::to_string(player.level));
					drawCell(palette().muted, player.vocation);
					drawCell(palette().muted, fmt::format("{}, {}, {}", player.x, player.y, player.z));
				}
			}
			ImGui::EndTable();
		}

		if (hasTotals) {
			ImGui::Separator();
			coloredText(palette().muted, tr(Text::Monsters));
			ImGui::SameLine();
			textUnformatted(std::to_string(snapshot->monsters));
			ImGui::SameLine(0.0F, px(20.0F));
			coloredText(palette().muted, tr(Text::Npcs));
			ImGui::SameLine();
			textUnformatted(std::to_string(snapshot->npcs));
		}
	}
}
