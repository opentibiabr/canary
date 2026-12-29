/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition_effects.hpp"
#include "creatures/creatures_definitions.hpp"
#include "enums/player_icons.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <bitset>
	#include <cstdint>
	#include <memory>
	#include <optional>
	#include <string_view>
	#include <vector>
#endif

class Condition;
class ConditionSet;
class Creature;
class PropStream;
class PropWriteStream;

// A set of icons. The position of each bit is the number of the PlayerIcon.
using PlayerIconSet = std::bitset<static_cast<size_t>(PlayerIcon::Count)>;

struct LoadedCondition {
	enum class Status : uint8_t {
		// The condition is ready.
		Loaded,
		// The type is right but its values are wrong. Try to read the next one from the current position.
		Discarded,
		// There is no condition here. Stop reading the list.
		Stop,
	};

	Status status = Status::Stop;
	// Only when the status is Loaded.
	std::shared_ptr<Condition> condition;
};

// How a new condition starts.
struct ConditionOptions {
	ConditionId_t source = CONDITIONID_DEFAULT;
	// In milliseconds. -1 is permanent. It is ignored for damage, because the hits give it.
	int32_t duration = 0;
	// The change of speed of haste and paralysis. For light, the low byte is the level and the next one the color.
	int32_t number = 0;
	// The icon of the party is shown too.
	bool buff = false;
	uint32_t subId = 0;
	// It is saved even when it is permanent. Only some types accept it.
	bool persistent = false;
};

// What an attack gives to its copy of a condition.
struct AttackDetails {
	const Creature* caster = nullptr;
	SpellType_t source = SPELL_UNDEFINED;
	// Only for the condition that reduces the attack of a shield.
	std::optional<int32_t> shieldAttackReduction;
};

// What a regeneration gives and how often, in milliseconds.
struct RegenerationValues {
	uint32_t health = 0;
	uint32_t healthInterval = 0;
	uint32_t mana = 0;
	uint32_t manaInterval = 0;
};

// A damage that is drawn between two totals and spread in hits, from the first one down. 0 as the first hit chooses it.
struct DamageRange {
	int32_t minimum = 0;
	int32_t maximum = 0;
	int32_t firstHit = 0;
	int32_t interval = 0;
};

// A state of a creature. This class has what all types share. What a type does is in its effect, and what is only data is in
// the table of rules. While it is in a ConditionSet, only the set starts, ticks and ends it.
class Condition final {
	// Only this class can create it, but std::make_shared needs a public constructor.
	struct Key {
		explicit Key() = default;
	};

public:
	Condition(Key, ConditionId_t id, ConditionType_t type);
	Condition(const Condition &) = default;
	Condition &operator=(const Condition &) = delete;
	~Condition() = default;

	// Returns null for a type that does not exist.
	[[nodiscard]] static std::shared_ptr<Condition> create(ConditionType_t type, const ConditionOptions &options);
	// Returns null when the type is not a type of damage.
	[[nodiscard]] static std::shared_ptr<Condition> createDamage(ConditionType_t type, ConditionId_t source, uint32_t subId = 0);
	// The first hit waits for the interval. Returns null when the type is not a type of damage.
	[[nodiscard]] static std::shared_ptr<Condition> createDamage(ConditionType_t type, ConditionId_t source, const DamageRange &range);
	// A permanent regeneration, such as the one of an item. An interval of 0 is the default one.
	[[nodiscard]] static std::shared_ptr<Condition> createRegeneration(ConditionId_t source, const RegenerationValues &values);
	[[nodiscard]] static LoadedCondition load(PropStream &stream);
	// Writes everything except the final byte.
	void save(PropWriteStream &stream) const;

	// A copy that is not on any creature.
	[[nodiscard]] std::shared_ptr<Condition> clone() const;
	// The copy that an attack gives to its target. The type can change to another one with the same effect.
	[[nodiscard]] std::shared_ptr<Condition> cloneForAttack(ConditionType_t type, const AttackDetails &attack) const;
	// Changes the type to another one that uses the same effect. Returns false when it is not possible.
	bool convertTo(ConditionType_t type);

	// The setters return false, and change nothing, when the type does not use the value.
	bool setParameter(int32_t parameter, int32_t value);
	bool setCasterPosition(const Position &position);
	bool setSpeedFormula(float minimumFactor, float minimumBonus, float maximumFactor, float maximumBonus);
	bool setLook(const Outfit_t &look);
	bool setMonsterLook(std::string_view monsterName);
	// With -1 rounds the same hit repeats for ever.
	bool addDamage(int32_t rounds, int32_t interval, int32_t value);
	// Adds the hits that spread a total damage, from the first hit down to 1. The numbers are positive.
	void spreadDamage(int32_t total, int32_t firstHit, int32_t interval);
	bool setRegeneration(const RegenerationValues &values);
	bool setDamageSource(SpellType_t source);
	// From 0 to 50.
	bool setShieldAttackReduction(uint8_t reduction);
	// Sets the remaining time and the end time. -1 is permanent.
	void setDuration(int32_t duration);

	[[nodiscard]] ConditionId_t getId() const {
		return m_id;
	}
	[[nodiscard]] uint32_t getSubId() const {
		return m_subId;
	}
	[[nodiscard]] ConditionType_t getType() const {
		return m_type;
	}
	[[nodiscard]] int32_t getDuration() const {
		return m_duration;
	}
	[[nodiscard]] int64_t getEndTime() const {
		return m_endTime;
	}
	[[nodiscard]] bool isPermanent() const {
		return m_duration == -1;
	}
	[[nodiscard]] bool isBuff() const {
		return m_buff;
	}
	[[nodiscard]] uint32_t getOwner() const {
		return m_owner;
	}
	[[nodiscard]] uint8_t getDrainBodyStage() const {
		return m_drainBodyStage;
	}
	[[nodiscard]] PlayerIconSet getIcons() const;
	// The size of the damage that remains. It is 0 for other types.
	[[nodiscard]] int32_t getTotalDamage() const;
	[[nodiscard]] bool disablesDefense() const;

	[[nodiscard]] uint8_t getShieldAttackReduction() const;
	// A number that changes when the shield reduction is set and when the condition is renewed. Keep it when an attack
	// uses the reduction, and remove the condition only if the number is still the same.
	[[nodiscard]] uint16_t getRevision() const {
		return m_revision;
	}

	[[nodiscard]] bool isSaved() const;
	[[nodiscard]] bool leavesOnDeath(bool withoutSkillLoss) const;
	// The time did not pass, or it is permanent.
	[[nodiscard]] bool isInTime() const;
	// True from the start until it leaves the creature.
	[[nodiscard]] bool isRunning() const {
		return m_running.value;
	}

	[[nodiscard]] static bool isDamageType(ConditionType_t type);
	// The sizes of the hits that spread a total damage. Items use it too.
	[[nodiscard]] static std::vector<int32_t> generateDamageHits(int32_t total, int32_t firstHit) {
		return conditions::generateDamageHits(total, firstHit);
	}

	// Takes the values of a new condition with the same type, if its rule accepts them. The set does this for conditions
	// that are on a creature. The creature can be null when the effect does not need it.
	bool refresh(const std::shared_ptr<Creature> &creature, const Condition &other) {
		return refresh(creature, other, nullptr);
	}

private:
	friend class ConditionSet;
	friend class conditions::EffectContext;

	bool start(const std::shared_ptr<Creature> &creature, ConditionSet &set);
	// Returns false when the time of the condition is over.
	bool tick(const std::shared_ptr<Creature> &creature, uint32_t elapsed, ConditionSet &set);
	bool refresh(const std::shared_ptr<Creature> &creature, const Condition &other, ConditionSet* set);
	// Undoes the effect. The set calls it once, after it forgot the condition.
	void end(const std::shared_ptr<Creature> &creature, ConditionSet &set);
	// Gives again to the creature what the end of an equal condition took from it.
	void restore(const std::shared_ptr<Creature> &creature, ConditionSet &set);

	[[nodiscard]] bool acceptsDuration(int32_t duration) const;
	void extendDuration(int64_t time);
	static void playSound(const std::shared_ptr<Creature> &creature, uint16_t sound);

	// The saved values that every type has, after the ones that identify it.
	template <typename Self, typename Archive>
	static void saved(Self &self, Archive &archive);

	int64_t m_endTime = 0;
	int32_t m_duration = 0;
	uint32_t m_subId = 0;
	uint32_t m_owner = 0;
	uint16_t m_tickSound = 0;
	uint16_t m_addSound = 0;
	uint16_t m_revision = 0;
	ConditionType_t m_type;
	ConditionId_t m_id;
	uint8_t m_drainBodyStage = 0;
	bool m_buff = false;
	bool m_persistent = false;
	conditions::Unshared<bool> m_running;
	conditions::Effect m_effect;
};
