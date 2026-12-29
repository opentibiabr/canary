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
#endif

namespace gui {
	enum class Language : uint8_t {
		English,
		Portuguese,
		Last
	};

	/** Every text of the window. The server log is not translated. */
	enum class Text : uint8_t {
		Starting,
		Online,
		Closed,
		Maintenance,
		ShuttingDown,
		FailedToStart,
		FailedToStartHint,
		Uptime,
		Players,
		PlayersValue,
		Monsters,
		Npcs,
		Save,
		ReloadMenu,
		ReloadDisabled,
		Reload,
		ReloadQuestion,
		BroadcastMenu,
		Broadcast,
		BroadcastMessage,
		SendToAll,
		OpenServer,
		CloseServer,
		CloseServerQuestion,
		ShutDown,
		ShutDownQuestion,
		Exit,
		Saved,
		SaveStarted,
		SaveFailed,
		Reloaded,
		ReloadFailed,
		MessageSent,
		Cancel,
		DoNotAskAgain,
		SearchLog,
		Debug,
		Info,
		Warning,
		Error,
		Follow,
		FollowHint,
		Log,
		NoMatchingLines,
		Copy,
		SelectAll,
		Clear,
		OpenLogFile,
		Player,
		Level,
		Vocation,
		Position,
		Settings,
		Language,
		LanguageAutomatic,
		Theme,
		ThemeDark,
		ThemeLight,
		Layout,
		LayoutPanels,
		LayoutSidebar,
		AskBeforeReload,
		AskBeforeClose,
		ShutDownAlwaysAsks,
		SettingsNotSaved,
		Done,
		Last
	};

	/** Text in the language, in UTF-8. The ones with {} are formats, with the same arguments in every language. */
	[[nodiscard]] const char* translate(Language language, Text text);
}
