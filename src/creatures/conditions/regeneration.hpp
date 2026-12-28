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

class ConditionRegeneration final : public CloneableCondition<ConditionRegeneration, ConditionGeneric> {
public:
	using CloneableCondition::CloneableCondition;

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	// Buffs of a player follow the spell cooldown rate.
	uint32_t scaleTicks(const std::shared_ptr<Creature> &creature, uint32_t baseTicks) const;

	uint32_t internalHealthTicks = 0;
	uint32_t internalManaTicks = 0;

	uint32_t healthTicks = 1000;
	uint32_t manaTicks = 1000;
	uint32_t healthGain = 0;
	uint32_t manaGain = 0;
};

class ConditionManaShield final : public CloneableCondition<ConditionManaShield> {
public:
	using CloneableCondition::CloneableCondition;

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	uint32_t manaShield = 0;
};

class ConditionSoul final : public CloneableCondition<ConditionSoul, ConditionGeneric> {
public:
	using CloneableCondition::CloneableCondition;

	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	uint32_t internalSoulTicks = 0;
	uint32_t soulTicks = 0;
	uint32_t soulGain = 0;
};
