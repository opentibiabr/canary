/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/game_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <string_view>
#endif

class NetworkMessage;
struct ProtocolProfile;

namespace LoginWorldProfilePayload {
	struct Context {
		const ProtocolProfile* profile = nullptr;
		uint32_t playerId = 0;
		uint16_t serverBeat = 0;
		double speedA = 0;
		double speedB = 0;
		double speedC = 0;
		bool inlineBugReportAllowed = false;
		bool expertPvpEnabled = false;
		std::string_view storeImagesUrl;
		int32_t coinPackageSize = 0;
		WorldType_t worldType = WORLD_TYPE_PVP;
		bool isOtc = false;
		uint16_t otcV8Version = 0;
	};

	struct Result {
		bool usesModernWorldProfile = false;
		bool sendExivaRestrictions = false;
	};

	[[nodiscard]] Result writeLoginSuccess(NetworkMessage &msg, const Context &context);
}
