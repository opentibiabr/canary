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

class ConditionRegeneration final : public ConditionGeneric {
public:
	ConditionRegeneration(ConditionId_t initId, ConditionType_t initType, int32_t iniTicks, bool initBuff = false, uint32_t initSubId = 0);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	uint32_t getHealthTicks(const std::shared_ptr<Creature> &creature) const;
	uint32_t getManaTicks(const std::shared_ptr<Creature> &creature) const;

	std::shared_ptr<Condition> clone() const override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	uint32_t internalHealthTicks = 0;
	uint32_t internalManaTicks = 0;

	uint32_t healthTicks = 1000;
	uint32_t manaTicks = 1000;
	uint32_t healthGain = 0;
	uint32_t manaGain = 0;
};

class ConditionManaShield final : public Condition {
public:
	ConditionManaShield(ConditionId_t initId, ConditionType_t initType, int32_t iniTicks, bool initBuff = false, uint32_t initSubId = 0);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	std::shared_ptr<Condition> clone() const override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	uint32_t manaShield = 0;
};

class ConditionSoul final : public ConditionGeneric {
public:
	ConditionSoul(ConditionId_t initId, ConditionType_t initType, int32_t iniTicks, bool initBuff = false, uint32_t initSubId = 0);

	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	std::shared_ptr<Condition> clone() const override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	uint32_t internalSoulTicks = 0;
	uint32_t soulTicks = 0;
	uint32_t soulGain = 0;
};
