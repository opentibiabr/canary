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
#include <optional>
#include <span>

#include "server/network/message/networkmessage.hpp"

namespace BestiaryProtocol {
	enum class MonsterAttackType : uint8_t {
		None = 0,
		Melee = 1,
		Ranged = 2,
	};

	struct MonsterAttackProfile {
		MonsterAttackType type = MonsterAttackType::None;
		bool isSpellcaster = false;
	};

	[[nodiscard]] inline MonsterAttackProfile getMonsterAttackProfile(bool isHostile, int32_t targetDistance, bool hasSpellAttack) {
		if (!isHostile) {
			return {};
		}

		return {
			.type = targetDistance > 1 ? MonsterAttackType::Ranged : MonsterAttackType::Melee,
			.isSpellcaster = hasSpellAttack,
		};
	}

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

	struct CharmActionPayload {
		uint8_t action = 0;
		uint8_t charmId = 0;
		uint16_t raceId = 0;
	};

	[[nodiscard]] constexpr uint8_t getAvailableCharmSlots(bool isPremium, bool hasCharmExpansion, size_t usedCharmSlots) {
		if (isPremium && hasCharmExpansion) {
			return std::numeric_limits<uint8_t>::max();
		}

		const size_t totalCharmSlots = isPremium ? 6 : 2;
		return static_cast<uint8_t>(usedCharmSlots < totalCharmSlots ? totalCharmSlots - usedCharmSlots : 0);
	}

	inline std::optional<CharmActionPayload> readCharmAction(NetworkMessage &msg) {
		const auto initialPosition = msg.getBufferPosition();
		if (!msg.canRead(1)) {
			return std::nullopt;
		}

		CharmActionPayload payload {
			.action = msg.getByte(),
		};
		if (payload.action > 3 || (payload.action != 3 && !msg.canRead(1))) {
			msg.setBufferPosition(initialPosition);
			return std::nullopt;
		}
		if (payload.action != 3) {
			payload.charmId = msg.getByte();
		}
		if (payload.action == 1) {
			if (!msg.canRead(sizeof(uint16_t))) {
				msg.setBufferPosition(initialPosition);
				return std::nullopt;
			}
			payload.raceId = msg.get<uint16_t>();
		}
		if (msg.canRead(1)) {
			msg.setBufferPosition(initialPosition);
			return std::nullopt;
		}

		return payload;
	}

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
