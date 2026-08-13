/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2024 OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <span>

#include "server/network/message/networkmessage.hpp"

namespace BestiaryProtocol {
	struct MonsterSearchEntry {
		uint16_t raceId = 0;
		bool isNew = false;
		uint8_t progress = 0;
		uint8_t occurrence = 0;
		uint16_t animusBonus = 0;
	};

	struct MonsterTrackerEntry {
		uint16_t raceId = 0;
		uint32_t totalKills = 0;
		std::array<uint16_t, 3> stageKills {};
		bool isComplete = false;
	};

	inline void addModernMonsterSearchEntry(NetworkMessage &msg, const MonsterSearchEntry &entry) {
		msg.add<uint16_t>(entry.raceId);
		msg.addByte(entry.isNew ? 0x01 : 0x00);
		msg.addByte(entry.progress);
		if (entry.progress > 0) {
			msg.addByte(entry.occurrence);
			msg.addByte(entry.occurrence);
		}
		msg.add<uint16_t>(entry.animusBonus);
	}

	inline void writeMonsterTrackerEntries(NetworkMessage &msg, std::span<const MonsterTrackerEntry> entries) {
		const auto count = static_cast<uint8_t>(std::min<std::size_t>(entries.size(), std::numeric_limits<uint8_t>::max()));
		msg.addByte(count);
		for (const auto &entry : entries.first(count)) {
			msg.add<uint16_t>(entry.raceId);
			msg.add<uint32_t>(entry.totalKills);
			for (const uint16_t stageKills : entry.stageKills) {
				msg.add<uint16_t>(stageKills);
			}
			msg.addByte(entry.isComplete ? 0x01 : 0x00);
		}
	}
}
