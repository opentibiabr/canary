/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/movement/position.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstddef>
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <unordered_map>
#endif

class Monster;

// The marks of the raids on the map of the client. Many monsters can share the mark of one position, and it goes away with
// the last of them. The mark does not follow the monster.
class RaidMarkers {
public:
	// False when the monster is not alive in the game, already has a mark, or there are too many.
	bool add(const std::shared_ptr<Monster> &monster, const Position &position);
	// The game calls this for every creature that it removes, so most ids are unknown here.
	void remove(uint32_t creatureId);

	// How many monsters share the mark of each position.
	[[nodiscard]] const std::map<Position, uint32_t> &getPositions() const {
		return m_positions;
	}

private:
	static constexpr size_t maxMonsters = 4096;

	std::unordered_map<uint32_t, Position> m_monsters;
	// Ordered, because a player who enters the game receives the marks in this order.
	std::map<Position, uint32_t> m_positions;
};
