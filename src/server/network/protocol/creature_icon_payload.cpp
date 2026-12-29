/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/creature_icon_payload.hpp"

#include "creatures/creatures_definitions.hpp"
#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
#endif

namespace {
	std::vector<uint8_t> collectCreatureIcons(const std::vector<CreatureIcon> &icons) {
		std::array<bool, static_cast<size_t>(CreatureIconModifications_t::BountyTaskMonster) + 1> seen {};
		std::vector<uint8_t> values;
		values.reserve(icons.size());

		for (const auto &icon : icons) {
			if (icon.category == CreatureIconCategory_t::Quests) {
				continue;
			}

			const auto value = icon.serialize();
			if (value == 0 || value >= seen.size() || seen[value]) {
				continue;
			}

			seen[value] = true;
			values.emplace_back(value);
		}
		return values;
	}
}

void CreatureIconPayload::writeOtherIcons(NetworkMessage &msg, const std::vector<CreatureIcon> &icons, bool includeValueVisibility) {
	const auto count = static_cast<uint8_t>(std::min(icons.size(), MAX_OTHER_ICONS));
	msg.addByte(count);
	for (size_t index = 0; index < count; ++index) {
		const auto &icon = icons[index];
		msg.addByte(icon.serialize());
		msg.addByte(static_cast<uint8_t>(icon.category));
		msg.add<uint16_t>(icon.count);
		if (includeValueVisibility) {
			msg.addByte(icon.count != 0);
		}
	}
}

void CreatureIconPayload::writeCreatureIcons(NetworkMessage &msg, const std::vector<CreatureIcon> &icons) {
	const auto values = collectCreatureIcons(icons);
	msg.addByte(static_cast<uint8_t>(values.size()));
	for (const auto value : values) {
		msg.addByte(value);
	}
}

void CreatureIconPayload::writeOtherIconsUpdate(NetworkMessage &msg, uint32_t creatureId, const std::vector<CreatureIcon> &icons, bool includeValueVisibility) {
	msg.addByte(CREATURE_UPDATE_OPCODE);
	msg.add<uint32_t>(creatureId);
	msg.addByte(OTHER_ICONS_UPDATE_TYPE);
	writeOtherIcons(msg, icons, includeValueVisibility);
}

void CreatureIconPayload::writeCreatureIconsUpdate(NetworkMessage &msg, uint32_t creatureId, const std::vector<CreatureIcon> &icons) {
	msg.addByte(CREATURE_UPDATE_OPCODE);
	msg.add<uint32_t>(creatureId);
	msg.addByte(CREATURE_ICONS_UPDATE_TYPE);
	writeCreatureIcons(msg, icons);
}
