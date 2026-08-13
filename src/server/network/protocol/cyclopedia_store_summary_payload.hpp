/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/protocol_profile.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

namespace CyclopediaStoreSummaryProtocol {
	struct AccessState {
		uint8_t preySlots = 0;
		uint8_t preyWildcards = 0;
		bool permanentWeeklyTaskExpansion = false;
		uint8_t collectionTokens = 0;
		bool charmExpansion = false;
		uint8_t hirelings = 0;
	};

	[[nodiscard]] inline bool supports(const ProtocolProfile* profile) {
		return profile && profile->hasFeature(ProtocolFeature::CurrentPayload);
	}

	inline void writeAccessState(NetworkMessage &msg, const AccessState &state) {
		msg.addByte(state.preySlots);
		msg.addByte(state.preyWildcards);
		msg.addByte(state.permanentWeeklyTaskExpansion ? 0x01 : 0x00);
		msg.addByte(state.collectionTokens);
		msg.addByte(state.charmExpansion ? 0x01 : 0x00);
		msg.addByte(state.hirelings);
	}
}
