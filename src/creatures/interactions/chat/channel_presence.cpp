/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/interactions/chat/channel_presence.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

void ChannelPresence::add(uint32_t playerGuid, const ChannelKey &channel, ChannelTie tie) {
	auto &entries = m_players[playerGuid];
	auto entry = std::ranges::lower_bound(entries, channel, {}, &Entry::channel);
	if (entry == entries.end() || entry->channel != channel) {
		entry = entries.insert(entry, Entry { .channel = channel });
	}
	entry->ties.set(static_cast<size_t>(tie));
}

void ChannelPresence::remove(uint32_t playerGuid, const ChannelKey &channel, ChannelTie tie) {
	const auto player = m_players.find(playerGuid);
	if (player == m_players.end()) {
		return;
	}

	auto &entries = player->second;
	const auto entry = std::ranges::lower_bound(entries, channel, {}, &Entry::channel);
	if (entry == entries.end() || entry->channel != channel) {
		return;
	}

	entry->ties.reset(static_cast<size_t>(tie));
	if (entry->ties.any()) {
		return;
	}

	entries.erase(entry);
}

void ChannelPresence::release(uint32_t playerGuid) {
	const auto player = m_players.find(playerGuid);
	if (player != m_players.end() && player->second.empty()) {
		m_players.erase(player);
	}
}

std::optional<ChannelKey> ChannelPresence::getNext(uint32_t playerGuid, const ChannelKey &previous) const {
	const auto player = m_players.find(playerGuid);
	if (player == m_players.end()) {
		return std::nullopt;
	}

	const auto entry = std::ranges::upper_bound(player->second, previous, {}, &Entry::channel);
	return entry != player->second.end() ? std::optional(entry->channel) : std::nullopt;
}

std::optional<ChannelKey> ChannelPresence::getOwned(uint32_t playerGuid) const {
	const auto player = m_players.find(playerGuid);
	if (player == m_players.end()) {
		return std::nullopt;
	}

	const auto entry = std::ranges::find_if(player->second, [](const Entry &candidate) {
		return candidate.ties.test(static_cast<size_t>(ChannelTie::Owner));
	});
	return entry != player->second.end() ? std::optional(entry->channel) : std::nullopt;
}
