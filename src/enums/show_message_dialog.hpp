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

enum class ShowMessageDialogType : uint8_t {
	ImbuementSuccess = 0,
	ImbuementError = 1,
	ImbuementChanceFailed = 2,
	ImbuementStationGone = 3,
	ClearingSuccess = 10,
	ClearingError = 11,
	PreyMessage = 20,
	PreyError = 21,
	RetrieveError = 30,
	DailyRewardsDisabled = 40,
	ExaltationError = 50,
	BosstiaryPodiumReceived = 60,
	CapacityWarning = 70,
	ShowSpellbook = 80,
	NaggingMessage = 90,
};
