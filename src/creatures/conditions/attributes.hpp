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
	#include <array>
#endif

class Player;

class ConditionAttributes final : public ConditionGeneric {
public:
	ConditionAttributes(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff = false, uint32_t initSubId = 0);

	bool startCondition(std::shared_ptr<Creature> creature) final;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) final;
	void endCondition(std::shared_ptr<Creature> creature) final;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) final;

	bool setParam(ConditionParam_t param, int32_t value) final;
	uint8_t getShieldAttackDamageReductionBonus() const;
	void setShieldAttackDamageReductionBonus(int32_t value);
	uint64_t getShieldAttackRevision() const;

	std::shared_ptr<Condition> clone() const override;

	// serialization
	void serialize(PropWriteStream &propWriteStream) final;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) final;

private:
	// Helpers
	int32_t getAbsorbByIndex(uint8_t index) const;
	void setAbsorb(uint8_t index, int32_t value);
	int32_t getAbsorbPercentByIndex(uint8_t index) const;
	void setAbsorbPercent(uint8_t index, int32_t value);
	int32_t getIncreaseByIndex(uint8_t index) const;
	void setIncrease(uint8_t index, int32_t value);
	int32_t getIncreasePercentById(uint8_t index) const;
	void setIncreasePercent(uint8_t index, int32_t value);

	int32_t skills[SKILL_LAST + 1] = {};
	int32_t skillsPercent[SKILL_LAST + 1] = {};
	int32_t stats[STAT_LAST + 1] = {};
	int32_t statsPercent[STAT_LAST + 1] = {};
	int32_t buffsPercent[BUFF_LAST + 1] = {};
	int32_t buffs[BUFF_LAST + 1] = {};

	int32_t currentSkill = 0;
	int32_t currentStat = 0;
	int32_t currentBuff = 0;

	int8_t charmChanceModifier = 0;
	uint8_t shieldAttackDamageReductionBonus = 0;
	uint64_t shieldAttackRevision = 0;

	// 12.72 mechanics
	std::array<int32_t, COMBAT_COUNT> absorbs = {};
	std::array<int32_t, COMBAT_COUNT> absorbsPercent = {};
	std::array<int32_t, COMBAT_COUNT> increases = {};
	std::array<int32_t, COMBAT_COUNT> increasesPercent = {};

	bool disableDefense = false;

	void updatePercentStats(const std::shared_ptr<Player> &player);
	void updateStats(const std::shared_ptr<Player> &player) const;
	void updatePercentSkills(const std::shared_ptr<Player> &player);
	void updateSkills(const std::shared_ptr<Player> &player) const;
	void updateBuffs(const std::shared_ptr<Creature> &creature) const;

	// 12.72 mechanics
	void updatePercentAbsorbs(const std::shared_ptr<Creature> &creature);
	void updateAbsorbs(const std::shared_ptr<Creature> &creature) const;
	void updatePercentIncreases(const std::shared_ptr<Creature> &creature);
	void updateIncreases(const std::shared_ptr<Creature> &creature) const;
	void updateCharmChanceModifier(const std::shared_ptr<Creature> &creature) const;
	void updatePercentBuffs(const std::shared_ptr<Creature> &creature);
};
