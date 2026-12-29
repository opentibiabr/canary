/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
#endif

class Condition;
class Player;

// What the conditions of a player change in the rest of the player: messages, icons, the end of a fight, the mount and the
// mute. The player calls these functions and does nothing else about conditions. It is only a view, so create it to use it.
class PlayerConditions final {
public:
	explicit PlayerConditions(Player &player) :
		m_player(player) { }

	// A new condition entered. A refresh does not count.
	void entered(ConditionType_t type) const;
	// The last step of a condition that left.
	void left(ConditionType_t type) const;
	// Combat added or refreshed a condition.
	void inflicted(ConditionType_t type) const;
	// A cleanse removed the condition.
	void cleansed(ConditionType_t type) const;
	// Combat tries to remove the condition. One given by an item stays, and the item can break.
	void dispel(const std::shared_ptr<Condition> &condition) const;

	// The basic regeneration takes the values of the vocation.
	void followVocation() const;

	// Each mute is longer than the one before.
	void mute() const;
	[[nodiscard]] uint32_t mutedSeconds() const;

private:
	void leaveFight() const;
	void strainItem(uint8_t slot) const;

	Player &m_player;
};
