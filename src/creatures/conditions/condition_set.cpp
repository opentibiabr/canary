/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition_set.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_rules.hpp"
#include "creatures/creature.hpp"
#include "io/fileloader.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "lib/logging/logger.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <ranges>
	#include <utility>
#endif

namespace {
	bool isAlive(const std::shared_ptr<Condition> &place) {
		return place && place->isRunning();
	}
}

// While a pass exists the list only grows. The last one takes the dead places out.
class ConditionSet::Pass {
public:
	Pass(ConditionSet &set, const std::shared_ptr<Creature> &creature) :
		m_creature(creature), m_set(set) {
		++m_set.m_passes;
	}
	Pass(const Pass &) = delete;
	Pass &operator=(const Pass &) = delete;
	~Pass() {
		if (--m_set.m_passes == 0 && m_set.m_places.size() != m_set.m_size) {
			std::erase_if(m_set.m_places, [](const auto &place) { return !isAlive(place); });
			m_set.m_kept.clear();
		}
	}

	[[nodiscard]] const std::shared_ptr<Creature> &creature() const {
		return m_creature;
	}

private:
	// The caller holds the creature, which owns the set, until the end of the call.
	const std::shared_ptr<Creature> &m_creature;
	ConditionSet &m_set;
};

ConditionSet::~ConditionSet() = default;

void ConditionSet::Iterator::skipDead() {
	while (m_place != m_end && !isAlive(*m_place)) {
		++m_place;
	}
}

bool ConditionSet::add(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &added, bool attackerPlayer) {
	if (!creature || !added) {
		return false;
	}
	const Pass pass(*this, creature);
	const ConditionType_t type = added->getType();
	if (creature->isSuppress(type, attackerPlayer)) {
		return false;
	}
	// A pass releases no condition, so its address is enough.
	const auto findEqual = [this, type, id = added->getId(), subId = added->getSubId()] {
		const auto* place = find(type, id, subId);
		return place ? place->get() : nullptr;
	};
	if (auto* existing = findEqual()) {
		existing->refresh(creature, *added, this);
		return true;
	}
	// Only a condition that can enter needs a reference of its own.
	auto condition = added;
	if (condition->isRunning()) {
		g_logger().error("[{}] the condition of type {} is already on a creature. Add a copy of it.", __FUNCTION__, static_cast<int>(type));
		return false;
	}

	// A condition that left in this same pass can come back. Its dead place must not live again, but a pass can still be
	// using the condition, so it stays in memory.
	for (auto &place : m_places) {
		if (place == condition) {
			m_kept.push_back(std::move(place));
			place.reset();
		}
	}

	Starting starting { condition.get(), false, m_starting };
	m_starting = &starting;
	const bool started = condition->start(creature, *this);
	m_starting = starting.outer;
	if (!started) {
		return false;
	}
	// The start can add an equal condition. That one stays, because it is newer.
	if (starting.cancelled || findEqual()) {
		condition->end(creature, *this);
		if (auto* newer = findEqual()) {
			newer->restore(creature, *this);
		} else {
			restore(creature, type);
		}
		return !starting.cancelled;
	}

	enter(std::move(condition));
	creature->onAddCondition(type);
	return true;
}

void ConditionSet::enter(std::shared_ptr<Condition> condition) {
	m_types.set(condition->getType());
	m_places.push_back(std::move(condition));
	++m_size;
}

void ConditionSet::leave(const std::shared_ptr<Creature> &creature, Condition &condition) {
	const ConditionType_t type = condition.getType();
	condition.m_running.value = false;
	--m_size;
	m_types.set(type, std::ranges::any_of(*this, [type](const auto &other) { return other->getType() == type; }));
	condition.end(creature, *this);
	creature->onEndCondition(type);
}

template <typename Predicate>
void ConditionSet::removeWhere(const std::shared_ptr<Creature> &owner, Predicate &&predicate) {
	if (!owner) {
		return;
	}
	const Pass pass(*this, owner);
	for (Starting* starting = m_starting; starting; starting = starting->outer) {
		starting->cancelled = starting->cancelled || predicate(*starting->condition);
	}
	const size_t last = m_places.size();
	for (size_t position = 0; position < last; ++position) {
		if (isAlive(m_places[position]) && predicate(*m_places[position])) {
			leave(pass.creature(), *m_places[position]);
		}
	}
}

void ConditionSet::remove(const std::shared_ptr<Creature> &creature, ConditionType_t type) {
	if (mayHold(type)) {
		removeWhere(creature, [type](const Condition &condition) { return condition.getType() == type; });
	}
}

void ConditionSet::remove(const std::shared_ptr<Creature> &creature, ConditionType_t type, ConditionId_t id, bool forced) {
	if (!creature || !mayHold(type)) {
		return;
	}
	const auto matches = [type, id](const Condition &condition) { return condition.getType() == type && condition.getId() == id; };
	if (type == CONDITION_PARALYZE && !forced && std::ranges::any_of(*this, [&matches](const auto &condition) { return matches(*condition); })) {
		if (const int32_t delay = creature->getWalkDelay(); delay > 0) {
			g_dispatcher().scheduleEvent(
				static_cast<uint32_t>(delay), [creatureId = creature->getID(), type, id] { g_game().forceRemoveCondition(creatureId, type, id); }, "ConditionSet::remove"
			);
			return;
		}
	}
	removeWhere(creature, matches);
}

void ConditionSet::remove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &condition) {
	if (condition) {
		removeWhere(creature, [wanted = condition.get()](const Condition &other) { return &other == wanted; });
	}
}

ConditionType_t ConditionSet::activeOpposite(const Creature &creature, ConditionType_t type) const {
	const ConditionType_t opposite = conditions::ruleOf(type).opposite;
	return opposite != CONDITION_NONE && has(creature, opposite) ? opposite : CONDITION_NONE;
}

bool ConditionSet::restore(const std::shared_ptr<Creature> &creature, ConditionType_t type) {
	if (!creature || !contains(type)) {
		return false;
	}
	const Pass pass(*this, creature);
	for (size_t position = m_places.size(); position-- > 0;) {
		if (isAlive(m_places[position]) && m_places[position]->getType() == type) {
			m_places[position]->restore(pass.creature(), *this);
			return true;
		}
	}
	return false;
}

void ConditionSet::clear(const std::shared_ptr<Creature> &creature) {
	removeWhere(creature, [](const Condition &) { return true; });
}

void ConditionSet::removeOnDeath(const std::shared_ptr<Creature> &creature, bool withoutSkillLoss) {
	removeWhere(creature, [withoutSkillLoss](const Condition &condition) { return condition.leavesOnDeath(withoutSkillLoss); });
}

void ConditionSet::tick(const std::shared_ptr<Creature> &creature, uint32_t elapsed) {
	if (!creature || empty()) {
		return;
	}
	const Pass pass(*this, creature);
	// The size is read again each time: a condition added by another one runs in this same pass.
	for (size_t position = 0; position < m_places.size(); ++position) {
		if (!isAlive(m_places[position])) {
			continue;
		}
		// The place keeps the condition in memory until the pass ends.
		Condition &condition = *m_places[position];
		const bool continues = condition.tick(pass.creature(), elapsed, *this);
		if (!continues && isAlive(m_places[position])) {
			leave(pass.creature(), condition);
		}
	}
}

void ConditionSet::tickOne(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &condition, uint32_t elapsed) {
	if (!creature || !isAlive(condition)) {
		return;
	}
	const Pass pass(*this, creature);
	const auto kept = condition;
	kept->tick(pass.creature(), elapsed, *this);
}

template <typename Predicate>
const std::shared_ptr<Condition>* ConditionSet::findFirst(ConditionType_t type, Predicate &&matches) const {
	if (!contains(type)) {
		return nullptr;
	}
	for (const auto &place : m_places) {
		if (place && place->getType() == type && matches(*place) && place->isRunning()) {
			return &place;
		}
	}
	return nullptr;
}

const std::shared_ptr<Condition>* ConditionSet::find(ConditionType_t type, ConditionId_t id, uint32_t subId) const {
	return findFirst(type, [id, subId](const Condition &condition) { return condition.getSubId() == subId && condition.getId() == id; });
}

bool ConditionSet::has(const Creature &creature, ConditionType_t type, uint32_t subId) const {
	if (!contains(type) || creature.isSuppress(type, false)) {
		return false;
	}
	return findFirst(type, [subId](const Condition &condition) { return condition.getSubId() == subId && condition.isInTime(); }) != nullptr;
}

std::shared_ptr<Condition> ConditionSet::get(ConditionType_t type) const {
	const auto* place = findFirst(type, [](const Condition &) { return true; });
	return place ? *place : nullptr;
}

std::shared_ptr<Condition> ConditionSet::get(ConditionType_t type, ConditionId_t id, uint32_t subId) const {
	const auto* place = find(type, id, subId);
	return place ? *place : nullptr;
}

template <typename Predicate>
ConditionSet::Places ConditionSet::collect(Predicate &&predicate) const {
	Places result;
	std::ranges::copy_if(*this, std::back_inserter(result), [&predicate](const auto &condition) { return predicate(*condition); });
	return result;
}

ConditionSet::Places ConditionSet::all() const {
	return collect([](const Condition &) { return true; });
}

ConditionSet::Places ConditionSet::all(ConditionType_t type) const {
	if (!contains(type)) {
		return {};
	}
	return collect([type](const Condition &condition) { return condition.getType() == type; });
}

ConditionSet::Places ConditionSet::allCleansable(const Creature &creature) const {
	bool hasHex = false;
	return collect([&creature, &hasHex](const Condition &condition) {
		const auto type = condition.getType();
		if (!conditions::ruleOf(type).canBeCleansed || creature.isSuppress(type, false)) {
			return false;
		}
		return !conditions::isHex(type) || !std::exchange(hasHex, true);
	});
}

int32_t ConditionSet::longestDuration(ConditionType_t type) const {
	int32_t longest = 0;
	if (contains(type)) {
		for (const auto &condition : *this) {
			longest = condition->getType() == type ? std::max(longest, condition->getDuration()) : longest;
		}
	}
	return longest;
}

void ConditionSet::save(PropWriteStream &stream) const {
	for (const auto &condition : *this) {
		if (condition->isSaved()) {
			condition->save(stream);
			stream.write<uint8_t>(CONDITIONATTR_END);
		}
	}
}

namespace {
	template <typename Predicate>
	std::bitset<CONDITION_COUNT> typesWhere(Predicate &&predicate) {
		std::bitset<CONDITION_COUNT> types;
		for (const auto &rule : conditions::conditionRules) {
			types.set(rule.type, predicate(rule));
		}
		return types;
	}
}

bool ConditionSet::hurtsInProtectionZone() const {
	static const auto hurtingTypes = typesWhere([](const auto &rule) { return rule.hurtsInProtectionZone; });
	return (m_types & hurtingTypes).any();
}

bool ConditionSet::isDefenseDisabled() const {
	// Only the types that use modifiers can disable it.
	static const auto modifierTypes = typesWhere([](const auto &rule) { return rule.effect == conditions::effectIndex<conditions::ModifierEffect>(); });
	return (m_types & modifierTypes).any() && std::ranges::any_of(*this, [](const auto &condition) { return condition->disablesDefense(); });
}
