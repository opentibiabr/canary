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
	#include <cstddef>
	#include <cstdint>
	#include <vector>
#endif

class NetworkMessage;
struct CreatureIcon;

namespace CreatureIconPayload {
	constexpr uint8_t CREATURE_UPDATE_OPCODE = 0x8B;
	constexpr uint8_t OTHER_ICONS_UPDATE_TYPE = 14;
	constexpr uint8_t CREATURE_ICONS_UPDATE_TYPE = 15;
	constexpr size_t MAX_OTHER_ICONS = 3;

	void writeOtherIcons(NetworkMessage &msg, const std::vector<CreatureIcon> &icons, bool includeValueVisibility);
	void writeCreatureIcons(NetworkMessage &msg, const std::vector<CreatureIcon> &icons);
	void writeOtherIconsUpdate(NetworkMessage &msg, uint32_t creatureId, const std::vector<CreatureIcon> &icons, bool includeValueVisibility);
	void writeCreatureIconsUpdate(NetworkMessage &msg, uint32_t creatureId, const std::vector<CreatureIcon> &icons);
}
