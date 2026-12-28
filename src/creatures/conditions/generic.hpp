/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition.hpp"

/**
 * A state that only lasts for some time. Other systems check whether the creature has it.
 */
class ConditionGeneric : public CloneableCondition<ConditionGeneric> {
public:
	using CloneableCondition::CloneableCondition;

	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;
};

/**
 * Serenity state of the Monk vocation. The client is told when it starts and when it ends.
 */
class ConditionSerene final : public CloneableCondition<ConditionSerene, ConditionGeneric> {
public:
	using CloneableCondition::CloneableCondition;

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
};
