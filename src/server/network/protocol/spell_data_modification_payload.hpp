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
	#include <map>
	#include <vector>
#endif

class NetworkMessage;

enum class SpellDataModificationType : uint8_t {
	Mana = 0,
	CooldownMilliseconds = 1,
	PrimaryGroupCooldownMilliseconds = 2,
	SecondaryGroupCooldownMilliseconds = 3,
};

struct SpellDataModification {
	uint16_t spellId = 0;
	SpellDataModificationType type = SpellDataModificationType::Mana;
	uint32_t value = 0;
};

struct CachedSpellDataModification {
	uint32_t effectiveValue = 0;
	uint32_t baseValue = 0;

	bool operator==(const CachedSpellDataModification &) const = default;
};

using SpellDataModificationCache = std::map<uint32_t, CachedSpellDataModification>;
using SpellDataModificationValues = std::map<uint32_t, uint32_t>;

namespace SpellDataModificationPayload {
	constexpr uint8_t OPCODE = 0x60;

	[[nodiscard]] SpellDataModificationValues buildSerializedValues(
		const SpellDataModificationCache &previous,
		const SpellDataModificationCache &current,
		const SpellDataModificationValues &currentBaseValues
	);
	[[nodiscard]] bool write(NetworkMessage &msg, const std::vector<SpellDataModification> &modifications);
}
