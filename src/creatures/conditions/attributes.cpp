/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/attributes.hpp"

#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "io/fileloader.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <span>
	#include <stdexcept>
#endif

/**
 *  ConditionAttributes
 */

void ConditionAttributes::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (!creature) {
		return;
	}

	if (updateCondition(addCondition)) {
		setTicks(addCondition->getTicks());

		const std::shared_ptr<ConditionAttributes> &conditionAttrs = addCondition->static_self_cast<ConditionAttributes>();
		// Remove the old condition
		endCondition(creature);

		// Apply the new one
		std::ranges::copy(std::span(conditionAttrs->skills), skills);
		std::ranges::copy(std::span(conditionAttrs->skillsPercent), skillsPercent);
		std::ranges::copy(std::span(conditionAttrs->stats), stats);
		std::ranges::copy(std::span(conditionAttrs->statsPercent), statsPercent);
		std::ranges::copy(std::span(conditionAttrs->buffs), buffs);
		std::ranges::copy(std::span(conditionAttrs->buffsPercent), buffsPercent);

		absorbs = conditionAttrs->absorbs;
		absorbsPercent = conditionAttrs->absorbsPercent;
		increases = conditionAttrs->increases;
		increasesPercent = conditionAttrs->increasesPercent;
		charmChanceModifier = conditionAttrs->charmChanceModifier;
		shieldAttackDamageReductionBonus = conditionAttrs->shieldAttackDamageReductionBonus;
		++shieldAttackRevision;

		updatePercentBuffs(creature);
		updateBuffs(creature);
		updatePercentAbsorbs(creature);
		updateAbsorbs(creature);
		updatePercentIncreases(creature);
		updateIncreases(creature);
		updateCharmChanceModifier(creature);
		disableDefense = conditionAttrs->disableDefense;

		if (const auto &player = creature->getPlayer()) {
			updatePercentSkills(player);
			updateSkills(player);
			updatePercentStats(player);
			updateStats(player);
		}
	}
	if (drainBodyStage > 0) {
		creature->setWheelOfDestinyDrainBodyDebuff(drainBodyStage);
	}
}

bool ConditionAttributes::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_SKILLS) {
		return propStream.read<int32_t>(skills[currentSkill++]);
	} else if (attr == CONDITIONATTR_STATS) {
		return propStream.read<int32_t>(stats[currentStat++]);
	} else if (attr == CONDITIONATTR_BUFFS) {
		return propStream.read<int32_t>(buffs[currentBuff++]);
	} else if (attr == CONDITIONATTR_ABSORBS) {
		for (int32_t i = 0; i < CombatType_t::COMBAT_COUNT; ++i) {
			uint8_t index;
			int32_t value;
			if (!propStream.read<uint8_t>(index) || !propStream.read<int32_t>(value)) {
				return false;
			}

			setAbsorb(index, value);
		}

		return true;
	} else if (attr == CONDITIONATTR_INCREASES) {
		for (int32_t i = 0; i < CombatType_t::COMBAT_COUNT; ++i) {
			uint8_t index;
			int32_t value;
			if (!propStream.read<uint8_t>(index) || !propStream.read<int32_t>(value)) {
				return false;
			}

			setIncrease(index, value);
		}

		return true;
	} else if (attr == CONDITIONATTR_CHARM_CHANCE_MODIFIER) {
		return propStream.read<int8_t>(charmChanceModifier);
	} else if (attr == CONDITIONATTR_SHIELD_ATTACK_DAMAGE_REDUCTION_BONUS) {
		uint8_t value;
		if (!propStream.read<uint8_t>(value) || value > 50) {
			return false;
		}

		shieldAttackDamageReductionBonus = value;
		return true;
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionAttributes::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	for (int32_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_SKILLS);
		propWriteStream.write<int32_t>(skills[i]);
	}

	for (int32_t i = STAT_FIRST; i <= STAT_LAST; ++i) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_STATS);
		propWriteStream.write<int32_t>(stats[i]);
	}

	for (int32_t i = BUFF_FIRST; i <= BUFF_LAST; ++i) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_BUFFS);
		propWriteStream.write<int32_t>(buffs[i]);
	}

	// Save attribute absorbs
	propWriteStream.write<uint8_t>(CONDITIONATTR_ABSORBS);
	for (int32_t i = 0; i < CombatType_t::COMBAT_COUNT; ++i) {
		// Save index
		propWriteStream.write<uint8_t>(i);
		// Save percent
		propWriteStream.write<int32_t>(getAbsorbByIndex(i));
	}

	// Save attribute increases
	propWriteStream.write<uint8_t>(CONDITIONATTR_INCREASES);
	for (int32_t i = 0; i < CombatType_t::COMBAT_COUNT; ++i) {
		// Save index
		propWriteStream.write<uint8_t>(i);
		// Save percent
		propWriteStream.write<int32_t>(getIncreaseByIndex(i));
	}

	// Save charm percent
	propWriteStream.write<uint8_t>(CONDITIONATTR_CHARM_CHANCE_MODIFIER);
	propWriteStream.write<int8_t>(charmChanceModifier);

	if (shieldAttackDamageReductionBonus != 0) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_SHIELD_ATTACK_DAMAGE_REDUCTION_BONUS);
		propWriteStream.write<uint8_t>(shieldAttackDamageReductionBonus);
	}
}

ConditionAttributes::ConditionAttributes(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId) :
	ConditionGeneric(initId, initType, initTicks, initBuff, initSubId) { }

bool ConditionAttributes::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	creature->setUseDefense(!disableDefense);
	updatePercentBuffs(creature);
	updateBuffs(creature);
	// 12.72 mechanics
	updatePercentAbsorbs(creature);
	updateAbsorbs(creature);
	updatePercentIncreases(creature);
	updateIncreases(creature);
	updateCharmChanceModifier(creature);
	if (const auto &player = creature->getPlayer()) {
		updatePercentSkills(player);
		updateSkills(player);
		updatePercentStats(player);
		updateStats(player);
	}

	return true;
}

void ConditionAttributes::updatePercentStats(const std::shared_ptr<Player> &player) {
	for (int32_t i = STAT_FIRST; i <= STAT_LAST; ++i) {
		if (statsPercent[i] == 0) {
			continue;
		}

		switch (i) {
			case STAT_MAXHITPOINTS:
				stats[i] = static_cast<int32_t>(player->getMaxHealth() * ((statsPercent[i] - 100) / 100.f));
				break;

			case STAT_MAXMANAPOINTS:
				stats[i] = static_cast<int32_t>(player->getMaxMana() * ((statsPercent[i] - 100) / 100.f));
				break;

			case STAT_MAGICPOINTS:
				stats[i] = static_cast<int32_t>(player->getBaseMagicLevel() * ((statsPercent[i] - 100) / 100.f));
				break;

			case STAT_CAPACITY:
				stats[i] = static_cast<int32_t>(player->getCapacity() * (statsPercent[i] / 100.f));
				break;
		}
	}
}

void ConditionAttributes::updateStats(const std::shared_ptr<Player> &player) const {
	bool needUpdate = false;

	for (int32_t i = STAT_FIRST; i <= STAT_LAST; ++i) {
		if (stats[i]) {
			needUpdate = true;
			player->setVarStats(static_cast<stats_t>(i), stats[i]);
		}
	}

	if (needUpdate) {
		player->sendStats();
		player->sendSkills();
	}
}

void ConditionAttributes::updatePercentSkills(const std::shared_ptr<Player> &player) {
	for (uint8_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
		auto skill = static_cast<skills_t>(i);
		if (skillsPercent[skill] == 0) {
			continue;
		}

		int32_t unmodifiedSkill = player->getBaseSkill(skill);
		skills[skill] = static_cast<int32_t>(unmodifiedSkill * ((skillsPercent[skill] - 100) / 100.f));
	}
}

void ConditionAttributes::updateSkills(const std::shared_ptr<Player> &player) const {
	bool needUpdateSkills = false;

	for (int32_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
		if (skills[i]) {
			needUpdateSkills = true;
			player->setVarSkill(static_cast<skills_t>(i), skills[i]);
		}
	}

	if (needUpdateSkills) {
		player->sendSkills();
	}
}

void ConditionAttributes::updatePercentAbsorbs(const std::shared_ptr<Creature> &creature) {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto value = getAbsorbPercentByIndex(i);
		if (value == 0) {
			continue;
		}
		setAbsorb(i, std::round((100 - creature->getAbsorbPercent(indexToCombatType(i))) * value / 100.f));
	}
}

void ConditionAttributes::updateAbsorbs(const std::shared_ptr<Creature> &creature) const {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto value = getAbsorbByIndex(i);
		if (value == 0) {
			continue;
		}

		creature->setAbsorbPercent(indexToCombatType(i), value);
	}
}

void ConditionAttributes::updatePercentIncreases(const std::shared_ptr<Creature> &creature) {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto increasePercentValue = getIncreasePercentById(i);
		if (increasePercentValue == 0) {
			continue;
		}
		setIncrease(i, std::round((100 - creature->getIncreasePercent(indexToCombatType(i))) * increasePercentValue / 100.f));
	}
}

void ConditionAttributes::updateIncreases(const std::shared_ptr<Creature> &creature) const {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto increaseValue = getIncreaseByIndex(i);
		if (increaseValue == 0) {
			continue;
		}
		creature->setIncreasePercent(indexToCombatType(i), increaseValue);
	}
}

void ConditionAttributes::updateCharmChanceModifier(const std::shared_ptr<Creature> &creature) const {
	creature->setCharmChanceModifier(creature->getCharmChanceModifier() + charmChanceModifier);
}

void ConditionAttributes::updatePercentBuffs(const std::shared_ptr<Creature> &creature) {
	for (int32_t i = BUFF_FIRST; i <= BUFF_LAST; ++i) {
		if (buffsPercent[i] == 0) {
			continue;
		}

		int32_t actualBuff = creature->getBuff(i);
		buffs[i] = static_cast<int32_t>(actualBuff * ((buffsPercent[i] - 100) / 100.f));
	}
}

void ConditionAttributes::updateBuffs(const std::shared_ptr<Creature> &creature) const {
	bool needUpdate = false;
	for (int32_t i = BUFF_FIRST; i <= BUFF_LAST; ++i) {
		if (buffs[i]) {
			needUpdate = true;
			creature->setBuff(static_cast<buffs_t>(i), buffs[i]);
		}
	}
	if (creature->getMonster() && needUpdate) {
		g_game().updateCreatureIcon(creature);
	}
}

bool ConditionAttributes::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	return ConditionGeneric::executeCondition(creature, interval);
}

void ConditionAttributes::endCondition(std::shared_ptr<Creature> creature) {
	const auto &player = creature->getPlayer();
	if (player) {
		bool needUpdate = false;

		for (int32_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
			if (skills[i] || skillsPercent[i]) {
				needUpdate = true;
				player->setVarSkill(static_cast<skills_t>(i), -skills[i]);
			}
		}

		for (int32_t i = STAT_FIRST; i <= STAT_LAST; ++i) {
			if (stats[i]) {
				needUpdate = true;
				player->setVarStats(static_cast<stats_t>(i), -stats[i]);
			}
		}

		player->setCharmChanceModifier(player->getCharmChanceModifier() - charmChanceModifier);

		if (needUpdate) {
			player->sendStats();
			player->sendSkills();
		}
	}
	const bool isCripplingStanceDebuff = subId == static_cast<uint32_t>(AttrSubId_t::ExposedWeakness)
		|| subId == static_cast<uint32_t>(AttrSubId_t::SappedStrength);
	bool needUpdateIcons = isCripplingStanceDebuff && !creature->hasCondition(CONDITION_ATTRIBUTES, getSubId());
	for (int32_t i = BUFF_FIRST; i <= BUFF_LAST; ++i) {
		if (buffs[i]) {
			needUpdateIcons = true;
			creature->setBuff(static_cast<buffs_t>(i), -buffs[i]);
		}
	}
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto value = getAbsorbByIndex(i);
		if (value) {
			creature->setAbsorbPercent(indexToCombatType(i), -value);
		}
		auto increaseValue = getIncreaseByIndex(i);
		if (increaseValue > 0) {
			creature->setIncreasePercent(indexToCombatType(i), -increaseValue);
		}
	}

	if (creature->getMonster() && needUpdateIcons) {
		g_game().updateCreatureIcon(creature);
	}

	if (disableDefense) {
		creature->setUseDefense(true);
	}
}

bool ConditionAttributes::setParam(ConditionParam_t param, int32_t value) {
	bool ret = ConditionGeneric::setParam(param, value);

	switch (param) {
		case CONDITION_PARAM_SKILL_MELEE: {
			skills[SKILL_CLUB] = value;
			skills[SKILL_AXE] = value;
			skills[SKILL_SWORD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_MELEEPERCENT: {
			skillsPercent[SKILL_CLUB] = value;
			skillsPercent[SKILL_AXE] = value;
			skillsPercent[SKILL_SWORD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_FIST: {
			skills[SKILL_FIST] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_FISTPERCENT: {
			skillsPercent[SKILL_FIST] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_CLUB: {
			skills[SKILL_CLUB] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_CLUBPERCENT: {
			skillsPercent[SKILL_CLUB] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_SWORD: {
			skills[SKILL_SWORD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_SWORDPERCENT: {
			skillsPercent[SKILL_SWORD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_AXE: {
			skills[SKILL_AXE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_AXEPERCENT: {
			skillsPercent[SKILL_AXE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_DISTANCE: {
			skills[SKILL_DISTANCE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_DISTANCEPERCENT: {
			skillsPercent[SKILL_DISTANCE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_SHIELD: {
			skills[SKILL_SHIELD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_SHIELDPERCENT: {
			skillsPercent[SKILL_SHIELD] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_FISHING: {
			skills[SKILL_FISHING] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_FISHINGPERCENT: {
			skillsPercent[SKILL_FISHING] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_CRITICAL_HIT_CHANCE: {
			skills[SKILL_CRITICAL_HIT_CHANCE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_CRITICAL_HIT_DAMAGE: {
			skills[SKILL_CRITICAL_HIT_DAMAGE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_LIFE_LEECH_CHANCE: {
			skills[SKILL_LIFE_LEECH_CHANCE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_LIFE_LEECH_AMOUNT: {
			skills[SKILL_LIFE_LEECH_AMOUNT] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_MANA_LEECH_CHANCE: {
			skills[SKILL_MANA_LEECH_CHANCE] = value;
			return true;
		}

		case CONDITION_PARAM_SKILL_MANA_LEECH_AMOUNT: {
			skills[SKILL_MANA_LEECH_AMOUNT] = value;
			return true;
		}

		case CONDITION_PARAM_STAT_MAXHITPOINTS: {
			stats[STAT_MAXHITPOINTS] = value;
			return true;
		}

		case CONDITION_PARAM_STAT_MAXMANAPOINTS: {
			stats[STAT_MAXMANAPOINTS] = value;
			return true;
		}

		case CONDITION_PARAM_STAT_MAGICPOINTS: {
			stats[STAT_MAGICPOINTS] = value;
			return true;
		}

		case CONDITION_PARAM_STAT_MAXHITPOINTSPERCENT: {
			statsPercent[STAT_MAXHITPOINTS] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_STAT_MAXMANAPOINTSPERCENT: {
			statsPercent[STAT_MAXMANAPOINTS] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_STAT_MAGICPOINTSPERCENT: {
			statsPercent[STAT_MAGICPOINTS] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_DISABLE_DEFENSE: {
			disableDefense = (value != 0);
			return true;
		}

		case CONDITION_PARAM_STAT_CAPACITYPERCENT: {
			statsPercent[STAT_CAPACITY] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_HARMONYBONUS: {
			buffsPercent[BUFF_HARMONYBONUS] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_HEALINGDEALT: {
			buffsPercent[BUFF_HEALINGDEALT] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_HEALINGRECEIVED: {
			buffsPercent[BUFF_HEALINGRECEIVED] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_AUTOATTACKDEALT: {
			buffsPercent[BUFF_AUTOATTACKDEALT] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_DAMAGEDEALT: {
			buffsPercent[BUFF_DAMAGEDEALT] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_BUFF_DAMAGERECEIVED: {
			buffsPercent[BUFF_DAMAGERECEIVED] = std::max<int32_t>(0, value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_PHYSICALPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_PHYSICALDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_FIREPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_FIREDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_ENERGYPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_ENERGYDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_ICEPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_ICEDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_EARTHPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_EARTHDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_DEATHPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_DEATHDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_HOLYPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_HOLYDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_LIFEDRAINPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_LIFEDRAIN), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_MANADRAINPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_MANADRAIN), value);
			return true;
		}

		case CONDITION_PARAM_ABSORB_DROWNPERCENT: {
			setAbsorbPercent(combatTypeToIndex(COMBAT_DROWNDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_PHYSICALPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_PHYSICALDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_FIREPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_FIREDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_ENERGYPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_ENERGYDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_ICEPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_ICEDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_EARTHPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_EARTHDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_DEATHPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_DEATHDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_HOLYPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_HOLYDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_LIFEDRAINPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_LIFEDRAIN), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_MANADRAINPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_MANADRAIN), value);
			return true;
		}

		case CONDITION_PARAM_INCREASE_DROWNPERCENT: {
			setIncreasePercent(combatTypeToIndex(COMBAT_DROWNDAMAGE), value);
			return true;
		}

		case CONDITION_PARAM_CHARM_CHANCE_MODIFIER: {
			charmChanceModifier = static_cast<int8_t>(value);
			return true;
		}

		default:
			return ret;
	}
}

std::shared_ptr<Condition> ConditionAttributes::clone() const {
	return std::make_shared<ConditionAttributes>(*this);
}

uint8_t ConditionAttributes::getShieldAttackDamageReductionBonus() const {
	return shieldAttackDamageReductionBonus;
}

void ConditionAttributes::setShieldAttackDamageReductionBonus(int32_t value) {
	shieldAttackDamageReductionBonus = static_cast<uint8_t>(std::clamp(value, 0, 50));
	++shieldAttackRevision;
}

uint64_t ConditionAttributes::getShieldAttackRevision() const {
	return shieldAttackRevision;
}

int32_t ConditionAttributes::getAbsorbByIndex(uint8_t index) const {
	try {
		return absorbs.at(index);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in getAbsorbsValue: {}", index, e.what());
	}
	return 0;
}

void ConditionAttributes::setAbsorb(uint8_t index, int32_t value) {
	try {
		absorbs.at(index) = value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in setAbsorb: {}", index, e.what());
	}
}

int32_t ConditionAttributes::getAbsorbPercentByIndex(uint8_t index) const {
	try {
		return absorbsPercent.at(index);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in getAbsorbPercentByIndex: {}", index, e.what());
	}
	return 0;
}

void ConditionAttributes::setAbsorbPercent(uint8_t index, int32_t value) {
	try {
		absorbsPercent.at(index) = value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in setAbsorbPercent: {}", index, e.what());
	}
}

int32_t ConditionAttributes::getIncreaseByIndex(uint8_t index) const {
	try {
		return increases.at(index);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in getIncreaseByIndex: {}", index, e.what());
	}
	return 0;
}

void ConditionAttributes::setIncrease(uint8_t index, int32_t value) {
	try {
		increases.at(index) = value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in setIncrease: {}", index, e.what());
	}
}

int32_t ConditionAttributes::getIncreasePercentById(uint8_t index) const {
	try {
		return increasesPercent.at(index);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in getIncreasePercentById: {}", index, e.what());
	}
	return 0;
}

void ConditionAttributes::setIncreasePercent(uint8_t index, int32_t value) {
	try {
		increasesPercent.at(index) = value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index {} is out of range in setIncreasePercent: {}", index, e.what());
	}
}
