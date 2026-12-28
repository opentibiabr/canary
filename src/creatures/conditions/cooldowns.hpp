/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/generic.hpp"

class Player;

/**
 * Tells the client about a cooldown when it starts and when it is refreshed. The sub id says which cooldown it is.
 */
class ConditionCooldown : public ConditionGeneric {
public:
	using ConditionGeneric::ConditionGeneric;

	bool startCondition(std::shared_ptr<Creature> creature) final;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) final;

private:
	void notifyPlayer(const std::shared_ptr<Creature> &creature) const;
	virtual void sendCooldown(const std::shared_ptr<Player> &player) const = 0;
};

class ConditionSpellCooldown final : public CloneableCondition<ConditionSpellCooldown, ConditionCooldown> {
public:
	using CloneableCondition::CloneableCondition;

private:
	void sendCooldown(const std::shared_ptr<Player> &player) const override;
};

class ConditionSpellGroupCooldown final : public CloneableCondition<ConditionSpellGroupCooldown, ConditionCooldown> {
public:
	using CloneableCondition::CloneableCondition;

private:
	void sendCooldown(const std::shared_ptr<Player> &player) const override;
};
