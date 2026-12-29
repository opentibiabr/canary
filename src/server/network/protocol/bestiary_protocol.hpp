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
	enum class BossUnlockGrade : uint8_t {
		None = 0,
		Prowess = 1,
		Expertise = 2,
		Mastery = 3,
	};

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
		uint8_t difficulty = 0;
		uint8_t occurrence = 0;
		uint16_t animusBonus = 0;
	};

	struct CharmMonsterEntry {
		uint16_t raceId = 0;
		bool isFullyUnlocked = false;
		std::optional<uint8_t> assignedCharmId;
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

	struct BosstiarySlotData {
		uint8_t rarity = 0;
		uint32_t killCount = 0;
		uint16_t lootBonus = 0;
		uint8_t killBonus = 0;
		BossUnlockGrade unlockGrade = BossUnlockGrade::None;
		uint32_t removePrice = 0;
		bool inactive = false;
	};

	[[nodiscard]] constexpr uint8_t getAvailableCharmSlots(bool isPremium, bool hasCharmExpansion, size_t usedCharmSlots) {
		if (isPremium && hasCharmExpansion) {
			return std::numeric_limits<uint8_t>::max();
		}

		const size_t totalCharmSlots = isPremium ? 6 : 2;
		return static_cast<uint8_t>(usedCharmSlots < totalCharmSlots ? totalCharmSlots - usedCharmSlots : 0);
	}

	inline std::optional<CharmActionPayload> readCharmAction(NetworkMessage &msg, bool fixedLayout = false) {
		const auto initialPosition = msg.getBufferPosition();
		// OTClient sends the charm and the race for every action. The official client sends only what the action uses.
		if (fixedLayout) {
			constexpr size_t fixedSize = sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint16_t);
			if (!msg.canRead(fixedSize)) {
				return std::nullopt;
			}
			CharmActionPayload payload;
			payload.action = msg.getByte();
			payload.charmId = msg.getByte();
			payload.raceId = msg.get<uint16_t>();
			if (payload.action > 3 || msg.canRead(1)) {
				msg.setBufferPosition(initialPosition);
				return std::nullopt;
			}
			return payload;
		}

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

	[[nodiscard]] inline bool writeBosstiarySlotData(NetworkMessage &msg, const BosstiarySlotData &slot) {
		constexpr size_t payloadSize = sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint8_t);
		if (slot.unlockGrade > BossUnlockGrade::Mastery || !msg.canAdd(payloadSize)) {
			return false;
		}

		msg.addByte(slot.rarity);
		msg.add<uint32_t>(slot.killCount);
		msg.add<uint16_t>(slot.lootBonus);
		msg.addByte(slot.killBonus);
		msg.addByte(static_cast<uint8_t>(slot.unlockGrade));
		msg.add<uint32_t>(slot.inactive ? 0 : slot.removePrice);
		msg.addByte(slot.inactive ? 0x01 : 0x00);
		return true;
	}

	inline void addModernMonsterSearchEntry(NetworkMessage &msg, const MonsterSearchEntry &entry) {
		msg.add<uint16_t>(entry.raceId);
		msg.addByte(entry.isNew ? 0x01 : 0x00);
		msg.addByte(entry.progress);
		if (entry.progress > 0) {
			msg.addByte(entry.difficulty);
			msg.addByte(entry.occurrence);
		}
		msg.add<uint16_t>(entry.animusBonus);
	}

	[[nodiscard]] inline bool writeModernCharmMonsterEntries(NetworkMessage &msg, std::span<const CharmMonsterEntry> entries) {
		if (entries.size() > std::numeric_limits<uint16_t>::max()) {
			return false;
		}

		size_t payloadSize = sizeof(uint16_t);
		for (const auto &entry : entries) {
			payloadSize += sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint8_t);
			if (entry.assignedCharmId) {
				payloadSize += sizeof(uint8_t);
			}
		}
		if (!msg.canAdd(payloadSize)) {
			return false;
		}

		msg.add<uint16_t>(static_cast<uint16_t>(entries.size()));
		for (const auto &entry : entries) {
			msg.add<uint16_t>(entry.raceId);
			msg.addByte(entry.isFullyUnlocked ? 0x01 : 0x00);
			msg.addByte(entry.assignedCharmId ? 0x01 : 0x00);
			if (entry.assignedCharmId) {
				msg.addByte(*entry.assignedCharmId);
			}
		}
		return true;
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
