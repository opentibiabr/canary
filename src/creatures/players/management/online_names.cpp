/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/online_names.hpp"

#include "creatures/players/player.hpp"
#include "utils/tools.hpp"

void OnlineNames::add(const std::shared_ptr<Player> &player) {
	const auto name = asLowerCaseString(player->getName());
	m_players[name] = player;
	m_sortedNames.insert(name);
}

void OnlineNames::remove(const std::shared_ptr<Player> &player) {
	const auto name = asLowerCaseString(player->getName());
	m_players.erase(name);
	m_sortedNames.erase(name);
}

std::shared_ptr<Player> OnlineNames::find(const std::string &name) const {
	const auto it = m_players.find(name);
	return it != m_players.end() ? it->second.lock() : nullptr;
}

ReturnValue OnlineNames::findByStart(std::string_view start, std::shared_ptr<Player> &player) const {
	// The names with the same start are together, so the first one and the next one are enough to know the answer.
	const auto first = m_sortedNames.lower_bound(start);
	if (first == m_sortedNames.end() || !first->starts_with(start)) {
		return RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE;
	}

	const auto second = std::next(first);
	if (second != m_sortedNames.end() && second->starts_with(start)) {
		return RETURNVALUE_NAMEISTOOAMBIGUOUS;
	}

	player = find(*first);
	return player ? RETURNVALUE_NOERROR : RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE;
}
