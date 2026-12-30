/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/raids/raid_markers.hpp"

#include "creatures/monsters/monster.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"

namespace {
	void tellPlayers(const Position &position, bool isActive) {
		for (const auto &[playerId, player] : g_game().getPlayers()) {
			player->sendCyclopediaRaidMarker(position, isActive);
		}
	}

	// A script can remove the monster before its mark is asked for, and then nothing would take the mark away.
	[[nodiscard]] bool isInGame(const std::shared_ptr<Monster> &monster) {
		return monster && !monster->isRemoved() && monster->getHealth() > 0 && g_game().getMonsterByID(monster->getID()) == monster;
	}
}

bool RaidMarkers::add(const std::shared_ptr<Monster> &monster, const Position &position) {
	if (m_monsters.size() >= maxMonsters || !isInGame(monster) || !m_monsters.try_emplace(monster->getID(), position).second) {
		return false;
	}

	if (++m_positions[position] == 1) {
		tellPlayers(position, true);
	}
	return true;
}

void RaidMarkers::remove(uint32_t creatureId) {
	if (m_monsters.empty()) {
		return;
	}

	const auto monster = m_monsters.extract(creatureId);
	if (!monster) {
		return;
	}

	const auto shared = m_positions.find(monster.mapped());
	if (--shared->second == 0) {
		m_positions.erase(shared);
		tellPlayers(monster.mapped(), false);
	}
}
