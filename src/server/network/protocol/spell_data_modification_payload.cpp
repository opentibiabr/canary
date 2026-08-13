/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/spell_data_modification_payload.hpp"

#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
#endif

SpellDataModificationValues SpellDataModificationPayload::buildSerializedValues(
	const SpellDataModificationCache &previous,
	const SpellDataModificationCache &current,
	const SpellDataModificationValues &currentBaseValues
) {
	SpellDataModificationValues serializedValues;
	for (const auto &[key, values] : current) {
		serializedValues[key] = values.effectiveValue;
	}

	for (const auto &[key, previousValues] : previous) {
		if (current.contains(key)) {
			continue;
		}

		const auto currentBase = currentBaseValues.find(key);
		serializedValues[key] = currentBase != currentBaseValues.end() ? currentBase->second : previousValues.baseValue;
	}
	return serializedValues;
}

bool SpellDataModificationPayload::write(NetworkMessage &msg, const std::vector<SpellDataModification> &modifications) {
	if (modifications.size() > std::numeric_limits<uint16_t>::max()) {
		return false;
	}

	for (const auto &modification : modifications) {
		if (modification.spellId == 0 || modification.type > SpellDataModificationType::SecondaryGroupCooldownMilliseconds) {
			return false;
		}
	}

	constexpr size_t headerSize = sizeof(uint8_t) + sizeof(uint16_t);
	constexpr size_t recordSize = sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint32_t);
	const size_t payloadSize = headerSize + (modifications.size() * recordSize);
	if (!msg.canAdd(payloadSize)) {
		return false;
	}

	msg.addByte(OPCODE);
	msg.add<uint16_t>(static_cast<uint16_t>(modifications.size()));
	for (const auto &modification : modifications) {
		msg.add<uint16_t>(modification.spellId);
		msg.addByte(static_cast<uint8_t>(modification.type));
		msg.add<uint32_t>(modification.value);
	}
	return true;
}
