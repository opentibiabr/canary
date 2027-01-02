/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/waitlist.hpp"

#include "config/configmanager.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "lib/di/container.hpp"
#include "utils/tools.hpp"

#include "enums/account_type.hpp"

constexpr std::size_t SLOT_LIMIT_ONE = 5;
constexpr std::size_t SLOT_LIMIT_TWO = 10;
constexpr std::size_t SLOT_LIMIT_THREE = 20;
constexpr std::size_t SLOT_LIMIT_FOUR = 50;
constexpr std::size_t TIMEOUT_EXTRA = 15;

std::size_t LoginQueue::join(uint32_t playerGUID, bool isPremium, int64_t now) {
	auto &group = isPremium ? m_premium : m_regular;
	auto &otherGroup = isPremium ? m_regular : m_premium;
	std::erase_if(otherGroup, [playerGUID](const Entry &entry) { return entry.playerGUID == playerGUID; });

	auto it = std::ranges::find(group, playerGUID, &Entry::playerGUID);
	if (it == group.end()) {
		it = group.insert(group.end(), { playerGUID, 0 });
	}

	const auto place = getPlace(playerGUID);
	it->expiresAt = now + static_cast<int64_t>(WaitingList::getTime(place) + TIMEOUT_EXTRA) * 1000;
	return place;
}

void LoginQueue::leave(uint32_t playerGUID) {
	const auto isPlayer = [playerGUID](const Entry &entry) { return entry.playerGUID == playerGUID; };
	std::erase_if(m_premium, isPlayer);
	std::erase_if(m_regular, isPlayer);
}

void LoginQueue::removeExpired(int64_t now) {
	const auto isExpired = [now](const Entry &entry) { return entry.expiresAt <= now; };
	std::erase_if(m_premium, isExpired);
	std::erase_if(m_regular, isExpired);
}

std::size_t LoginQueue::getPlace(uint32_t playerGUID) const {
	std::size_t place = 0;
	for (const auto* group : { &m_premium, &m_regular }) {
		for (const auto &entry : *group) {
			++place;
			if (entry.playerGUID == playerGUID) {
				return place;
			}
		}
	}
	return 0;
}

WaitingList &WaitingList::getInstance() {
	return inject<WaitingList>();
}

std::size_t WaitingList::getTime(std::size_t slot) {
	if (slot < SLOT_LIMIT_ONE) {
		return 5;
	}
	if (slot < SLOT_LIMIT_TWO) {
		return 10;
	}
	if (slot < SLOT_LIMIT_THREE) {
		return 20;
	}
	if (slot < SLOT_LIMIT_FOUR) {
		return 60;
	}
	return 120;
}

bool WaitingList::clientLogin(const std::shared_ptr<Player> &player) {
	if (player->hasFlag(PlayerFlags_t::CanAlwaysLogin) || player->getAccountType() >= ACCOUNT_TYPE_GAMEMASTER) {
		m_queue.leave(player->getGUID());
		return true;
	}

	const auto maxPlayers = static_cast<uint32_t>(g_configManager().getNumber(MAX_PLAYERS));
	if (maxPlayers == 0 || (m_queue.empty() && g_game().getPlayersOnline() < maxPlayers)) {
		return true;
	}

	const auto now = OTSYS_TIME();
	m_queue.removeExpired(now);

	const auto place = m_queue.join(player->getGUID(), player->isPremium(), now);
	if (g_game().getPlayersOnline() + place > maxPlayers) {
		return false;
	}

	// There is a free place in the server for this player.
	m_queue.leave(player->getGUID());
	return true;
}

std::size_t WaitingList::getClientSlot(const std::shared_ptr<Player> &player) const {
	return m_queue.getPlace(player->getGUID());
}
