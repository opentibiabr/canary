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

#ifndef USE_PRECOMPILED_HEADERS
	#include <string>
#endif

class ConditionInvisible final : public ConditionGeneric {
public:
	ConditionInvisible(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff = false, uint32_t initSubId = 0);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	void endCondition(std::shared_ptr<Creature> creature) override;

	std::shared_ptr<Condition> clone() const override;
};

class ConditionOutfit final : public Condition {
public:
	ConditionOutfit(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff = false, uint32_t initSubId = 0);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) override;

	std::shared_ptr<Condition> clone() const override;

	void setOutfit(const Outfit_t &outfit);
	void setLazyMonsterOutfit(const std::string &monsterName);

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	Outfit_t outfit;
	std::string monsterName;
};

class ConditionLight final : public Condition {
public:
	ConditionLight(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, uint8_t initLightlevel, uint8_t initLightcolor);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> addCondition) override;

	std::shared_ptr<Condition> clone() const override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	LightInfo lightInfo { 1, 215 };
	uint32_t internalLightTicks = 0;
	uint32_t lightChangeInterval = 0;
};
