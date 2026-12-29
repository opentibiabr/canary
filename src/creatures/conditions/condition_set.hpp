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

#ifndef USE_PRECOMPILED_HEADERS
	#include <bitset>
	#include <cstddef>
	#include <cstdint>
	#include <iterator>
	#include <memory>
	#include <vector>
#endif

class Condition;
class Creature;
class PropWriteStream;

// The conditions of one creature, in the order they were added. The creature owns the set and gives itself to each call.
// The pointer it gives must stay valid and unchanged until the call returns.
//
// Any call to the server can come back to this set. While a pass is running, a condition that leaves stays in the list as
// a dead place until the last pass ends, so no position changes and no condition is released under a pass. New conditions go to the
// end. Only the execution of the conditions reaches them, the other passes do not.
//
// The const functions change nothing. Several threads can call them at once while nobody changes the set.
class ConditionSet {
	using Places = std::vector<std::shared_ptr<Condition>>;

public:
	// Walks over the conditions in the order of addition. A change in the set makes it invalid, so use all() to get a list
	// when the loop adds or removes conditions.
	class Iterator {
	public:
		using iterator_category = std::forward_iterator_tag;
		using value_type = std::shared_ptr<Condition>;
		using difference_type = std::ptrdiff_t;
		using pointer = const value_type*;
		using reference = const value_type &;

		Iterator() = default;
		reference operator*() const {
			return *m_place;
		}
		pointer operator->() const {
			return std::to_address(m_place);
		}
		Iterator &operator++() {
			++m_place;
			skipDead();
			return *this;
		}
		Iterator operator++(int) {
			Iterator before = *this;
			++*this;
			return before;
		}
		bool operator==(const Iterator &other) const {
			return m_place == other.m_place;
		}

	private:
		friend class ConditionSet;
		Iterator(Places::const_iterator place, Places::const_iterator end) :
			m_place(place), m_end(end) {
			skipDead();
		}
		void skipDead();

		Places::const_iterator m_place;
		Places::const_iterator m_end;
	};

	ConditionSet() = default;
	ConditionSet(const ConditionSet &) = delete;
	ConditionSet &operator=(const ConditionSet &) = delete;
	~ConditionSet();

	// Adds the condition, or refreshes the one with the same type, source and sub id. Returns true also when the refresh
	// changes nothing.
	bool add(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &added, bool attackerPlayer = false);

	// Removes all of the type at once.
	void remove(const std::shared_ptr<Creature> &creature, ConditionType_t type);
	// Removes all of the type and source. A paralysis waits for the next step of the creature, unless it is forced.
	void remove(const std::shared_ptr<Creature> &creature, ConditionType_t type, ConditionId_t id, bool forced = false);
	// Removes this one at once, if it is here.
	void remove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &condition);
	// Gives again what the newest condition of the type gave, after another one took it away. Returns false when none is left.
	bool restore(const std::shared_ptr<Creature> &creature, ConditionType_t type);
	void clear(const std::shared_ptr<Creature> &creature);
	// Removes what the creature loses when it dies.
	void removeOnDeath(const std::shared_ptr<Creature> &creature, bool withoutSkillLoss);

	// Runs all conditions and removes the ones that ended.
	void tick(const std::shared_ptr<Creature> &creature, uint32_t elapsed);
	// Runs only this one. It is not removed, even if its time is over.
	void tickOne(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &condition, uint32_t elapsed);

	// There is one of the type in the set, even if it is suppressed or its time is over. Constant time.
	[[nodiscard]] bool contains(ConditionType_t type) const {
		return type < m_types.size() && m_types[type];
	}
	// False when a removal of the type has nothing to do. A condition that is starting also counts. Constant time.
	[[nodiscard]] bool mayHold(ConditionType_t type) const {
		return contains(type) || m_starting;
	}
	// The creature counts as having it: not suppressed and in time. Constant time when there is none of the type.
	[[nodiscard]] bool has(const Creature &creature, ConditionType_t type, uint32_t subId = 0) const;
	// The type that must leave when this one enters, such as paralysis for haste. It is "none" when the creature does not
	// have it.
	[[nodiscard]] ConditionType_t activeOpposite(const Creature &creature, ConditionType_t type) const;
	// The first of the type, or null.
	[[nodiscard]] std::shared_ptr<Condition> get(ConditionType_t type) const;
	[[nodiscard]] std::shared_ptr<Condition> get(ConditionType_t type, ConditionId_t id, uint32_t subId = 0) const;
	[[nodiscard]] Places all() const;
	[[nodiscard]] Places all(ConditionType_t type) const;
	// The ones that a cleanse can choose. Suppressed ones do not count, and the levels of the hex give one choice.
	[[nodiscard]] Places allCleansable(const Creature &creature) const;
	// The longest remaining time among the ones of the type. It is 0 without one, and permanent ones do not count.
	[[nodiscard]] int32_t longestDuration(ConditionType_t type) const;

	// Writes the ones that are saved, each with its final byte.
	void save(PropWriteStream &stream) const;

	// One of them lets the creature be hurt in a protection zone.
	[[nodiscard]] bool hurtsInProtectionZone() const;
	// The defense is disabled while at least one condition disables it.
	[[nodiscard]] bool isDefenseDisabled() const;

	[[nodiscard]] bool empty() const {
		return m_size == 0;
	}
	[[nodiscard]] size_t size() const {
		return m_size;
	}
	[[nodiscard]] Iterator begin() const {
		return { m_places.begin(), m_places.end() };
	}
	[[nodiscard]] Iterator end() const {
		return { m_places.end(), m_places.end() };
	}

private:
	class Pass;

	// A condition that is starting and is not in the list yet. If something removes it meanwhile, it must not enter.
	struct Starting {
		const Condition* condition = nullptr;
		bool cancelled = false;
		Starting* outer = nullptr;
	};

	// The first place with a condition of the type that also matches, or null. Constant time when there is none of the type.
	template <typename Predicate>
	[[nodiscard]] const std::shared_ptr<Condition>* findFirst(ConditionType_t type, Predicate &&matches) const;
	// The place of the condition, or null. A new condition can move the places, but the condition itself stays.
	[[nodiscard]] const std::shared_ptr<Condition>* find(ConditionType_t type, ConditionId_t id, uint32_t subId) const;
	void enter(std::shared_ptr<Condition> condition);
	// Takes the condition out of the list, undoes its effect and tells the creature.
	void leave(const std::shared_ptr<Creature> &creature, Condition &condition);
	template <typename Predicate>
	void removeWhere(const std::shared_ptr<Creature> &owner, Predicate &&predicate);
	template <typename Predicate>
	[[nodiscard]] Places collect(Predicate &&predicate) const;

	Places m_places;
	// Conditions that lost their dead place, until the last pass ends. Almost always empty.
	Places m_kept;
	Starting* m_starting = nullptr;
	// The types that are in the set.
	std::bitset<CONDITION_COUNT> m_types;
	uint32_t m_size = 0;
	uint32_t m_passes = 0;
};
