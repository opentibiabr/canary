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

#ifndef USE_PRECOMPILED_HEADERS
	#include <list>
#endif

class ConditionDamage final : public Condition {
public:
	ConditionDamage() = default;
	ConditionDamage(ConditionId_t intiId, ConditionType_t initType, bool initBuff = false, uint32_t initSubId = 0);

	static void generateDamageList(int32_t amount, int32_t start, std::list<int32_t> &list);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;

	std::shared_ptr<Condition> clone() const override;

	bool setParam(ConditionParam_t param, int32_t value) override;

	bool addDamage(int32_t rounds, int32_t time, int32_t value);
	bool doForceUpdate() const;
	int32_t getTotalDamage() const;
	void setSourceSpellType(SpellType_t spellType);

	// serialization
	void serialize(PropWriteStream &propWriteStream) override;
	bool unserializeProp(ConditionAttr_t attr, PropStream &propStream) override;

private:
	int32_t maxDamage = 0;
	int32_t minDamage = 0;
	int32_t startDamage = 0;
	int32_t periodDamage = 0;
	int32_t periodDamageTick = 0;
	int32_t tickInterval = 2000;

	bool forceUpdate = false;
	bool delayed = false;
	bool field = false;
	SpellType_t sourceSpellType = SPELL_UNDEFINED;

	bool init();

	std::list<IntervalInfo> damageList;

	bool getNextDamage(int32_t &damage);
	bool doDamage(const std::shared_ptr<Creature> &creature, int32_t healthChange, bool start = false) const;

	bool updateCondition(const std::shared_ptr<Condition> &addCondition) override;
};
