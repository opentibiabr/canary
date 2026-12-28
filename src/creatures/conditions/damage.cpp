/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/damage.hpp"

#include "creatures/combat/combat.hpp"
#include "creatures/players/player.hpp"
#include "enums/player_icons.hpp"
#include "game/game.hpp"
#include "io/fileloader.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
#endif

/**
 *  ConditionDamage
 */

bool ConditionDamage::setParam(ConditionParam_t param, int32_t value) {
	bool ret = Condition::setParam(param, value);

	switch (param) {
		case CONDITION_PARAM_FORCEUPDATE:
			forceUpdate = (value != 0);
			return true;

		case CONDITION_PARAM_DELAYED:
			delayed = (value != 0);
			return true;

		case CONDITION_PARAM_MAXVALUE:
			maxDamage = std::abs(value);
			break;

		case CONDITION_PARAM_MINVALUE:
			minDamage = std::abs(value);
			break;

		case CONDITION_PARAM_STARTVALUE:
			startDamage = std::abs(value);
			break;

		case CONDITION_PARAM_TICKINTERVAL:
			tickInterval = std::abs(value);
			break;

		case CONDITION_PARAM_PERIODICDAMAGE:
			periodDamage = value;
			break;

		case CONDITION_PARAM_FIELD:
			field = (value != 0);
			break;

		default:
			return ret;
	}

	return ret;
}

bool ConditionDamage::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_DELAYED) {
		uint8_t value;
		if (!propStream.read<uint8_t>(value)) {
			return false;
		}

		delayed = (value != 0);
		return true;
	} else if (attr == CONDITIONATTR_PERIODDAMAGE) {
		return propStream.read<int32_t>(periodDamage);
	} else if (attr == CONDITIONATTR_OWNER) {
		return propStream.read<uint32_t>(owner);
	} else if (attr == CONDITIONATTR_SOURCE_SPELL_TYPE) {
		uint8_t value;
		if (!propStream.read<uint8_t>(value) || value > static_cast<uint8_t>(SPELL_RUNE)) {
			return false;
		}

		sourceSpellType = static_cast<SpellType_t>(value);
		return true;
	} else if (attr == CONDITIONATTR_INTERVALDATA) {
		IntervalInfo damageInfo {};
		if (!propStream.read<IntervalInfo>(damageInfo)) {
			return false;
		}

		damageList.emplace_back(damageInfo);
		if (ticks != -1) {
			setTicks(ticks + damageInfo.interval);
		}
		return true;
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionDamage::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	propWriteStream.write<uint8_t>(CONDITIONATTR_DELAYED);
	propWriteStream.write<uint8_t>(delayed);

	propWriteStream.write<uint8_t>(CONDITIONATTR_PERIODDAMAGE);
	propWriteStream.write<int32_t>(periodDamage);

	if (owner != 0) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_OWNER);
		propWriteStream.write<uint32_t>(owner);
	}

	if (sourceSpellType != SPELL_UNDEFINED) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_SOURCE_SPELL_TYPE);
		propWriteStream.write<uint8_t>(static_cast<uint8_t>(sourceSpellType));
	}

	for (const IntervalInfo &intervalInfo : damageList) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_INTERVALDATA);
		propWriteStream.write<IntervalInfo>(intervalInfo);
	}
}

bool ConditionDamage::updateCondition(const std::shared_ptr<Condition> &addCondition) {
	const auto &conditionDamage = addCondition->static_self_cast<ConditionDamage>();
	if (conditionDamage->doForceUpdate()) {
		return true;
	}

	if (ticks == -1 && conditionDamage->ticks > 0) {
		return false;
	}

	return conditionDamage->getTotalDamage() > getTotalDamage();
}

bool ConditionDamage::addDamage(int32_t rounds, int32_t time, int32_t value) {
	time = std::max<int32_t>(time, EVENT_CREATURE_THINK_INTERVAL);
	if (rounds == -1) {
		// periodic damage
		periodDamage = value;
		setParam(CONDITION_PARAM_TICKINTERVAL, time);
		setParam(CONDITION_PARAM_TICKS, -1);
		return true;
	}

	if (periodDamage > 0) {
		return false;
	}

	// rounds, time, damage
	for (int32_t i = 0; i < rounds; ++i) {
		IntervalInfo damageInfo {};
		damageInfo.interval = time;
		damageInfo.timeLeft = time;
		damageInfo.value = value;

		damageList.emplace_back(damageInfo);

		if (ticks != -1) {
			setTicks(ticks + damageInfo.interval);
		}
	}

	return true;
}

bool ConditionDamage::doForceUpdate() const {
	return forceUpdate;
}

bool ConditionDamage::init() {
	if (periodDamage != 0) {
		return true;
	}

	if (damageList.empty()) {
		setTicks(0);

		int32_t amount = uniform_random(minDamage, maxDamage);
		if (amount != 0) {
			if (startDamage > maxDamage) {
				startDamage = maxDamage;
			} else if (startDamage == 0) {
				startDamage = std::max<int32_t>(1, std::ceil(amount / 20.0));
			}

			std::list<int32_t> list;
			ConditionDamage::generateDamageList(amount, startDamage, list);
			for (int32_t value : list) {
				addDamage(1, tickInterval, -value);
			}
		}
	}
	return !damageList.empty();
}

bool ConditionDamage::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	if (!init()) {
		return false;
	}

	if (!delayed) {
		int32_t damage;
		if (getNextDamage(damage)) {
			return doDamage(creature, damage, true);
		}
	}
	return true;
}

bool ConditionDamage::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	if (periodDamage != 0) {
		periodDamageTick += interval;

		if (periodDamageTick >= tickInterval) {
			periodDamageTick = 0;
			doDamage(creature, periodDamage);
		}
	} else if (!damageList.empty()) {
		IntervalInfo &damageInfo = damageList.front();

		bool bRemove = (ticks != -1);
		creature->onTickCondition(getType(), bRemove);
		damageInfo.timeLeft -= interval;

		if (damageInfo.timeLeft <= 0) {
			int32_t damage = damageInfo.value;

			if (bRemove) {
				damageList.pop_front();
			} else {
				damageInfo.timeLeft = damageInfo.interval;
			}

			doDamage(creature, damage);
		}

		if (!bRemove) {
			if (ticks > 0) {
				endTime += interval;
			}

			interval = 0;
		}
	}

	return Condition::executeCondition(creature, interval);
}

bool ConditionDamage::getNextDamage(int32_t &damage) {
	if (periodDamage != 0) {
		damage = periodDamage;
		return true;
	} else if (!damageList.empty()) {
		IntervalInfo &damageInfo = damageList.front();
		damage = damageInfo.value;
		if (ticks != -1) {
			damageList.pop_front();
		}
		return true;
	}
	return false;
}

bool ConditionDamage::doDamage(const std::shared_ptr<Creature> &creature, int32_t healthChange, bool start) const {
	// Only perform checks and assign attacker if owner is not 0, keeping a const reference to the shared_ptr
	const auto &attacker = (owner != 0) ? (g_game().getPlayerByGUID(owner) ? g_game().getPlayerByGUID(owner)->getCreature() : g_game().getCreatureByID(owner)) : nullptr;
	const auto &attackerPlayer = attacker ? attacker->getPlayer() : nullptr;
	if (creature->isSuppress(getType(), attackerPlayer != nullptr)) {
		return true;
	}

	CombatDamage damage;
	damage.origin = ORIGIN_CONDITION;
	damage.primary.value = healthChange;
	damage.primary.type = Combat::ConditionToDamageType(conditionType);
	const bool isSpellOrRune = sourceSpellType == SPELL_INSTANT || sourceSpellType == SPELL_RUNE;
	if (attackerPlayer && isSpellOrRune) {
		damage.damageMultiplier += attackerPlayer->getVirtuePartyBonusPercent(VOCATION_SORCERER_CIP);
	}

	if (field && creature->getPlayer() && attackerPlayer) {
		damage.primary.value = static_cast<int32_t>(std::round(damage.primary.value / 2.));
	}

	if (!creature->isAttackable() || Combat::canDoCombat(attacker, creature, damage.primary.type != COMBAT_HEALING) != RETURNVALUE_NOERROR) {
		if (!creature->isInGhostMode() && !creature->getNpc()) {
			g_game().addMagicEffect(creature->getPosition(), CONST_ME_POFF);
		}
		return false;
	}

	if (g_game().combatBlockHit(damage, attacker, creature, false, false, field, !start)) {
		return false;
	}

	if (creature && tickSound != SoundEffect_t::SILENCE) {
		g_game().sendSingleSoundEffect(creature->getPosition(), tickSound, creature);
	}

	return g_game().combatChangeHealth(attacker, creature, damage);
}

void ConditionDamage::endCondition(std::shared_ptr<Creature>) {
	//
}

void ConditionDamage::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (addCondition->getType() != conditionType) {
		return;
	}

	if (!updateCondition(addCondition)) {
		return;
	}

	const std::shared_ptr<ConditionDamage> &conditionDamage = addCondition->static_self_cast<ConditionDamage>();

	setTicks(addCondition->getTicks());
	owner = conditionDamage->owner;
	maxDamage = conditionDamage->maxDamage;
	minDamage = conditionDamage->minDamage;
	startDamage = conditionDamage->startDamage;
	tickInterval = conditionDamage->tickInterval;
	periodDamage = conditionDamage->periodDamage;
	sourceSpellType = conditionDamage->sourceSpellType;
	int32_t nextTimeLeft = tickInterval;

	if (!damageList.empty()) {
		// save previous timeLeft
		IntervalInfo &damageInfo = damageList.front();
		nextTimeLeft = damageInfo.timeLeft;
		damageList.clear();
	}

	damageList = conditionDamage->damageList;

	if (init()) {
		if (!damageList.empty()) {
			// restore last timeLeft
			IntervalInfo &damageInfo = damageList.front();
			damageInfo.timeLeft = nextTimeLeft;
		}

		if (!delayed) {
			int32_t damage;
			if (getNextDamage(damage)) {
				doDamage(creature, damage, true);
			}
		}
	}
}

int32_t ConditionDamage::getTotalDamage() const {
	int32_t result;
	if (!damageList.empty()) {
		result = 0;
		for (const IntervalInfo &intervalInfo : damageList) {
			result += intervalInfo.value;
		}
	} else {
		result = minDamage + (maxDamage - minDamage) / 2;
	}
	return std::abs(result);
}

void ConditionDamage::setSourceSpellType(SpellType_t spellType) {
	sourceSpellType = spellType;
}

std::unordered_set<PlayerIcon> ConditionDamage::getIcons() const {
	auto icons = Condition::getIcons();
	switch (conditionType) {
		case CONDITION_FIRE:
			icons.insert(PlayerIcon::Burn);
			break;

		case CONDITION_ENERGY:
			icons.insert(PlayerIcon::Energy);
			break;

		case CONDITION_DROWN:
			icons.insert(PlayerIcon::Drowning);
			break;

		case CONDITION_POISON:
			icons.insert(PlayerIcon::Poison);
			break;

		case CONDITION_FREEZING:
			icons.insert(PlayerIcon::Freezing);
			break;

		case CONDITION_DAZZLED:
			icons.insert(PlayerIcon::Dazzled);
			break;

		case CONDITION_CURSED:
			icons.insert(PlayerIcon::Cursed);
			break;

		case CONDITION_BLEEDING:
			icons.insert(PlayerIcon::Bleeding);
			break;

		default:
			break;
	}
	return icons;
}

std::shared_ptr<Condition> ConditionDamage::clone() const {
	return std::make_shared<ConditionDamage>(*this);
}

ConditionDamage::ConditionDamage(ConditionId_t intiId, ConditionType_t initType, bool initBuff, uint32_t initSubId) :
	Condition(intiId, initType, 0, initBuff, initSubId) { }

void ConditionDamage::generateDamageList(int32_t amount, int32_t start, std::list<int32_t> &list) {
	amount = std::abs(amount);
	int32_t sum = 0;
	double x1, x2;

	for (int32_t i = start; i > 0; --i) {
		int32_t n = start + 1 - i;
		int32_t med = (n * amount) / start;

		do {
			sum += i;
			list.emplace_back(i);

			x1 = std::fabs(1.0 - ((static_cast<float>(sum)) + i) / med);
			x2 = std::fabs(1.0 - (static_cast<float>(sum) / med));
		} while (x1 < x2);
	}
}
