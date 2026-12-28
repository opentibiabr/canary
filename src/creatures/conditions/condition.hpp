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
#include "game/movement/position.hpp"
#include "lua/global/shared_object.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <unordered_set>
#endif

enum class PlayerIcon : uint8_t;

class Creature;
class ConditionDamage;
class PropStream;
class PropWriteStream;

class Condition : public SharedObject {
public:
	Condition() = default;
	Condition(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff = false, uint32_t initSubId = 0, bool isPersistent = false);
	virtual ~Condition() = default;

	virtual bool startCondition(std::shared_ptr<Creature> creature);
	virtual bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval);
	// Undoes the effect. The default is for conditions that have nothing to undo.
	virtual void endCondition(std::shared_ptr<Creature> creature);
	virtual void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) = 0;
	virtual std::unordered_set<PlayerIcon> getIcons() const;
	ConditionId_t getId() const;
	uint32_t getSubId() const;

	virtual std::shared_ptr<Condition> clone() const = 0;

	ConditionType_t getType() const;
	void setType(ConditionType_t type);
	int64_t getEndTime() const;
	int32_t getTicks() const;
	void setTicks(int32_t newTicks);

	static std::shared_ptr<ConditionDamage> createDamageCondition(ConditionId_t id, ConditionType_t type, bool buff = false, uint32_t subId = 0);
	static std::shared_ptr<Condition> createCondition(ConditionId_t id, ConditionType_t type, int32_t ticks, int32_t param = 0, bool buff = false, uint32_t subId = 0, bool isPersistent = false);
	static std::shared_ptr<Condition> createCondition(PropStream &propStream);

	virtual bool setParam(ConditionParam_t param, int32_t value);
	virtual bool setPositionParam(ConditionParam_t param, const Position &pos);

	// serialization
	bool unserialize(PropStream &propStream);
	virtual void serialize(PropWriteStream &propWriteStream);
	virtual bool unserializeProp(ConditionAttr_t attr, PropStream &propStream);

	bool isPersistent() const;
	bool isRemovableOnDeath() const;

protected:
	uint32_t owner = 0;
	uint8_t drainBodyStage = 0;
	int64_t endTime {};
	uint32_t subId {};
	int32_t ticks {};
	ConditionType_t conditionType {};
	ConditionId_t id {};
	bool isBuff {};
	bool m_isPersistent {};

	virtual bool updateCondition(const std::shared_ptr<Condition> &addCondition);

	// Takes the duration of a new condition, unless this one should be kept. Returns false when it is kept.
	bool refreshDuration(const std::shared_ptr<Condition> &newCondition);

	SoundEffect_t tickSound = SoundEffect_t::SILENCE;
	SoundEffect_t addSound = SoundEffect_t::SILENCE;
};

/**
 * Implements clone() for the class Derived, which extends Base.
 */
template <typename Derived, typename Base = Condition>
class CloneableCondition : public Base {
public:
	using Base::Base;

	std::shared_ptr<Condition> clone() const override {
		return std::make_shared<Derived>(static_cast<const Derived &>(*this));
	}
};
