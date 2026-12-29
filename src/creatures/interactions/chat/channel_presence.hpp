/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/interactions/chat/channel_rules.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <bitset>
	#include <cstdint>
	#include <optional>
	#include <unordered_map>
	#include <vector>
#endif

// What ties a player to a channel.
enum class ChannelTie : uint8_t {
	Member,
	Invited,
	Owner,
};

// Knows, for each player, the channels they have a tie with, so nobody has to ask every channel. The channels keep it up
// to date. It holds only numbers: the player is the id from the database.
class ChannelPresence {
public:
	void add(uint32_t playerGuid, const ChannelKey &channel, ChannelTie tie);
	void remove(uint32_t playerGuid, const ChannelKey &channel, ChannelTie tie);
	// Releases the memory of a player who left the game, if no tie is left.
	void release(uint32_t playerGuid);

	// The first channel of the player after this one, in the order of the keys. A walk with it stays correct when a channel
	// enters or leaves between two steps.
	[[nodiscard]] std::optional<ChannelKey> getNext(uint32_t playerGuid, const ChannelKey &previous) const;
	// The first channel that the player owns.
	[[nodiscard]] std::optional<ChannelKey> getOwned(uint32_t playerGuid) const;

private:
	struct Entry {
		ChannelKey channel;
		std::bitset<magic_enum::enum_count<ChannelTie>()> ties {};
	};

	// The entries of a player are sorted by channel, and none is without ties. The list of a player stays when it is empty,
	// because who closes a channel often opens another.
	std::unordered_map<uint32_t, std::vector<Entry>> m_players;
};
