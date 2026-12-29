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
#include "enums/player_icons.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <optional>
	#include <unordered_set>
	#include <vector>
#endif

class Condition;
class Monster;
class Player;
struct Abilities;

// What the conditions of a player change in the rest of the player, and what the player does with them: messages, icons, the
// end of a fight, the mount, the mute, the cooldowns and the items. It is only a view, so create it to use it.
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
	// The conditions that a cleanse can choose now.
	[[nodiscard]] std::vector<std::shared_ptr<Condition>> cleansable() const;
	// Removes the type and protects the player from it for some seconds. The levels of the hex count as one condition.
	void cleanse(ConditionType_t type) const;
	// The charm can remove one condition when this monster attacks. Returns true when it did, and the attack gives none.
	// The summon of a player does not activate it.
	[[nodiscard]] bool cleanseAttackOf(const Monster &monster) const;
	// Combat tries to remove the condition. One given by an item stays, and the item can break.
	void dispel(const std::shared_ptr<Condition> &condition) const;

	// The basic regeneration takes the values of the vocation.
	void followVocation() const;
	// The player slept in a bed. Uses the time of the regeneration and returns how many gains the player had. It is empty
	// without a regeneration.
	[[nodiscard]] std::optional<uint32_t> regenerateAsleep(uint32_t seconds) const;
	// Takes the time offline, in milliseconds, from the mutes.
	void passOfflineTime(int32_t milliseconds) const;

	// What an item gives while it is equipped. The source is its slot. The states are invisibility, mana shield and
	// regeneration, and the care is the suppression of conditions. The regeneration starts with the care.
	void startItemStates(ConditionId_t source, const Abilities &abilities) const;
	void startItemCare(ConditionId_t source, const Abilities &abilities) const;
	void endItemStates(ConditionId_t source, const Abilities &abilities) const;
	void endItemCare(const Abilities &abilities) const;

	// The player cannot attack for a short time after a change of floor or zone.
	void pacifyAfterStairs() const;

	// Momentum takes two seconds from the spells and from the groups of special spells.
	void shortenByMomentum() const;
	// Takes the time from the cooldowns of the spells that spend or build harmony, or from all when none is asked. A time of 0
	// ends them.
	void shortenCooldowns(bool spenders, bool builders, int32_t milliseconds) const;

	// The icons to show, in the order of the conditions. It stops at the first condition that reaches the maximum.
	[[nodiscard]] std::unordered_set<PlayerIcon> icons(size_t maximum) const;

	// The player yells, and the wait for the next yell starts. Game masters do not wait. Returns false when the player still
	// has to wait.
	[[nodiscard]] bool startYell() const;
	// Each mute is longer than the one before.
	void mute() const;
	[[nodiscard]] uint32_t mutedSeconds() const;

private:
	void leaveFight() const;
	void strainItem(uint8_t slot) const;

	Player &m_player;
};
