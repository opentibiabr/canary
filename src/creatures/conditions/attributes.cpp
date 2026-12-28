/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/attributes.hpp"

#include "creatures/conditions/attribute_stream.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <span>
#endif

namespace {
	using CombatValues = std::array<int32_t, COMBAT_COUNT>;

	// Each value is saved with its index. Values with an unknown index are skipped.
	bool readCombatValues(PropStream &propStream, CombatValues &values) {
		for (size_t i = 0; i < values.size(); ++i) {
			uint8_t index;
			int32_t value;
			if (!propStream.read<uint8_t>(index) || !propStream.read<int32_t>(value)) {
				return false;
			}

			if (index >= values.size()) {
				g_logger().error("[{}] Combat index {} is out of range", __FUNCTION__, index);
				continue;
			}

			values[index] = value;
		}

		return true;
	}

	// The values are saved in order. Values after the last expected one are skipped.
	bool readNextValue(PropStream &propStream, std::span<int32_t> values, int32_t &current) {
		int32_t value;
		if (!propStream.read<int32_t>(value)) {
			return false;
		}

		if (static_cast<size_t>(current) >= values.size()) {
			g_logger().error("[{}] More than {} values were saved", __FUNCTION__, values.size());
			return true;
		}

		values[current++] = value;
		return true;
	}

	void writeCombatValues(PropWriteStream &propWriteStream, ConditionAttr_t attribute, const CombatValues &values) {
		propWriteStream.write<uint8_t>(attribute);
		for (size_t i = 0; i < values.size(); ++i) {
			propWriteStream.write<uint8_t>(static_cast<uint8_t>(i));
			propWriteStream.write<int32_t>(values[i]);
		}
	}
} // namespace

void ConditionAttributes::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (!creature) {
		return;
	}

	if (refreshDuration(addCondition)) {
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
		disableDefense = conditionAttrs->disableDefense;

		applyEffects(creature);
	}
	if (drainBodyStage > 0) {
		creature->setWheelOfDestinyDrainBodyDebuff(drainBodyStage);
	}
}

bool ConditionAttributes::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_SKILLS) {
		return readNextValue(propStream, skills, currentSkill);
	} else if (attr == CONDITIONATTR_STATS) {
		return readNextValue(propStream, stats, currentStat);
	} else if (attr == CONDITIONATTR_BUFFS) {
		return readNextValue(propStream, buffs, currentBuff);
	} else if (attr == CONDITIONATTR_ABSORBS) {
		return readCombatValues(propStream, absorbs);
	} else if (attr == CONDITIONATTR_INCREASES) {
		return readCombatValues(propStream, increases);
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
		writeAttribute<int32_t>(propWriteStream, CONDITIONATTR_SKILLS, skills[i]);
	}

	for (int32_t i = STAT_FIRST; i <= STAT_LAST; ++i) {
		writeAttribute<int32_t>(propWriteStream, CONDITIONATTR_STATS, stats[i]);
	}

	for (int32_t i = BUFF_FIRST; i <= BUFF_LAST; ++i) {
		writeAttribute<int32_t>(propWriteStream, CONDITIONATTR_BUFFS, buffs[i]);
	}

	writeCombatValues(propWriteStream, CONDITIONATTR_ABSORBS, absorbs);
	writeCombatValues(propWriteStream, CONDITIONATTR_INCREASES, increases);
	writeAttribute<int8_t>(propWriteStream, CONDITIONATTR_CHARM_CHANCE_MODIFIER, charmChanceModifier);

	if (shieldAttackDamageReductionBonus != 0) {
		writeAttribute<uint8_t>(propWriteStream, CONDITIONATTR_SHIELD_ATTACK_DAMAGE_REDUCTION_BONUS, shieldAttackDamageReductionBonus);
	}
}

bool ConditionAttributes::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	applyEffects(creature);

	return true;
}

void ConditionAttributes::applyEffects(const std::shared_ptr<Creature> &creature) {
	if (disableDefense) {
		creature->setUseDefense(false);
	}

	updatePercentBuffs(creature);
	updateBuffs(creature);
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
		auto value = absorbsPercent[i];
		if (value == 0) {
			continue;
		}
		absorbs[i] = std::round((100 - creature->getAbsorbPercent(indexToCombatType(i))) * value / 100.f);
	}
}

void ConditionAttributes::updateAbsorbs(const std::shared_ptr<Creature> &creature) const {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto value = absorbs[i];
		if (value == 0) {
			continue;
		}

		creature->setAbsorbPercent(indexToCombatType(i), value);
	}
}

void ConditionAttributes::updatePercentIncreases(const std::shared_ptr<Creature> &creature) {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto increasePercentValue = increasesPercent[i];
		if (increasePercentValue == 0) {
			continue;
		}
		increases[i] = std::round((100 - creature->getIncreasePercent(indexToCombatType(i))) * increasePercentValue / 100.f);
	}
}

void ConditionAttributes::updateIncreases(const std::shared_ptr<Creature> &creature) const {
	for (uint8_t i = 0; i < COMBAT_COUNT; i++) {
		auto increaseValue = increases[i];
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

		if (needUpdate) {
			player->sendStats();
			player->sendSkills();
		}
	}
	creature->setCharmChanceModifier(creature->getCharmChanceModifier() - charmChanceModifier);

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
		auto value = absorbs[i];
		if (value) {
			creature->setAbsorbPercent(indexToCombatType(i), -value);
		}
		auto increaseValue = increases[i];
		if (increaseValue != 0) {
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

int32_t* ConditionAttributes::findAttribute(ConditionParam_t param) {
	switch (param) {
		case CONDITION_PARAM_SKILL_FIST:
			return &skills[SKILL_FIST];
		case CONDITION_PARAM_SKILL_FISTPERCENT:
			return &skillsPercent[SKILL_FIST];
		case CONDITION_PARAM_SKILL_CLUB:
			return &skills[SKILL_CLUB];
		case CONDITION_PARAM_SKILL_CLUBPERCENT:
			return &skillsPercent[SKILL_CLUB];
		case CONDITION_PARAM_SKILL_SWORD:
			return &skills[SKILL_SWORD];
		case CONDITION_PARAM_SKILL_SWORDPERCENT:
			return &skillsPercent[SKILL_SWORD];
		case CONDITION_PARAM_SKILL_AXE:
			return &skills[SKILL_AXE];
		case CONDITION_PARAM_SKILL_AXEPERCENT:
			return &skillsPercent[SKILL_AXE];
		case CONDITION_PARAM_SKILL_DISTANCE:
			return &skills[SKILL_DISTANCE];
		case CONDITION_PARAM_SKILL_DISTANCEPERCENT:
			return &skillsPercent[SKILL_DISTANCE];
		case CONDITION_PARAM_SKILL_SHIELD:
			return &skills[SKILL_SHIELD];
		case CONDITION_PARAM_SKILL_SHIELDPERCENT:
			return &skillsPercent[SKILL_SHIELD];
		case CONDITION_PARAM_SKILL_FISHING:
			return &skills[SKILL_FISHING];
		case CONDITION_PARAM_SKILL_FISHINGPERCENT:
			return &skillsPercent[SKILL_FISHING];
		case CONDITION_PARAM_SKILL_CRITICAL_HIT_CHANCE:
			return &skills[SKILL_CRITICAL_HIT_CHANCE];
		case CONDITION_PARAM_SKILL_CRITICAL_HIT_DAMAGE:
			return &skills[SKILL_CRITICAL_HIT_DAMAGE];
		case CONDITION_PARAM_SKILL_LIFE_LEECH_CHANCE:
			return &skills[SKILL_LIFE_LEECH_CHANCE];
		case CONDITION_PARAM_SKILL_LIFE_LEECH_AMOUNT:
			return &skills[SKILL_LIFE_LEECH_AMOUNT];
		case CONDITION_PARAM_SKILL_MANA_LEECH_CHANCE:
			return &skills[SKILL_MANA_LEECH_CHANCE];
		case CONDITION_PARAM_SKILL_MANA_LEECH_AMOUNT:
			return &skills[SKILL_MANA_LEECH_AMOUNT];
		case CONDITION_PARAM_STAT_MAXHITPOINTS:
			return &stats[STAT_MAXHITPOINTS];
		case CONDITION_PARAM_STAT_MAXMANAPOINTS:
			return &stats[STAT_MAXMANAPOINTS];
		case CONDITION_PARAM_STAT_MAGICPOINTS:
			return &stats[STAT_MAGICPOINTS];
		case CONDITION_PARAM_ABSORB_PHYSICALPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_PHYSICALDAMAGE)];
		case CONDITION_PARAM_ABSORB_FIREPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_FIREDAMAGE)];
		case CONDITION_PARAM_ABSORB_ENERGYPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_ENERGYDAMAGE)];
		case CONDITION_PARAM_ABSORB_ICEPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_ICEDAMAGE)];
		case CONDITION_PARAM_ABSORB_EARTHPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_EARTHDAMAGE)];
		case CONDITION_PARAM_ABSORB_DEATHPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_DEATHDAMAGE)];
		case CONDITION_PARAM_ABSORB_HOLYPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_HOLYDAMAGE)];
		case CONDITION_PARAM_ABSORB_LIFEDRAINPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_LIFEDRAIN)];
		case CONDITION_PARAM_ABSORB_MANADRAINPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_MANADRAIN)];
		case CONDITION_PARAM_ABSORB_DROWNPERCENT:
			return &absorbsPercent[combatTypeToIndex(COMBAT_DROWNDAMAGE)];
		case CONDITION_PARAM_INCREASE_PHYSICALPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_PHYSICALDAMAGE)];
		case CONDITION_PARAM_INCREASE_FIREPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_FIREDAMAGE)];
		case CONDITION_PARAM_INCREASE_ENERGYPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_ENERGYDAMAGE)];
		case CONDITION_PARAM_INCREASE_ICEPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_ICEDAMAGE)];
		case CONDITION_PARAM_INCREASE_EARTHPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_EARTHDAMAGE)];
		case CONDITION_PARAM_INCREASE_DEATHPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_DEATHDAMAGE)];
		case CONDITION_PARAM_INCREASE_HOLYPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_HOLYDAMAGE)];
		case CONDITION_PARAM_INCREASE_LIFEDRAINPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_LIFEDRAIN)];
		case CONDITION_PARAM_INCREASE_MANADRAINPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_MANADRAIN)];
		case CONDITION_PARAM_INCREASE_DROWNPERCENT:
			return &increasesPercent[combatTypeToIndex(COMBAT_DROWNDAMAGE)];
		default:
			return nullptr;
	}
}

int32_t* ConditionAttributes::findNonNegativeAttribute(ConditionParam_t param) {
	switch (param) {
		case CONDITION_PARAM_STAT_MAXHITPOINTSPERCENT:
			return &statsPercent[STAT_MAXHITPOINTS];
		case CONDITION_PARAM_STAT_MAXMANAPOINTSPERCENT:
			return &statsPercent[STAT_MAXMANAPOINTS];
		case CONDITION_PARAM_STAT_MAGICPOINTSPERCENT:
			return &statsPercent[STAT_MAGICPOINTS];
		case CONDITION_PARAM_STAT_CAPACITYPERCENT:
			return &statsPercent[STAT_CAPACITY];
		case CONDITION_PARAM_BUFF_HARMONYBONUS:
			return &buffsPercent[BUFF_HARMONYBONUS];
		case CONDITION_PARAM_BUFF_HEALINGDEALT:
			return &buffsPercent[BUFF_HEALINGDEALT];
		case CONDITION_PARAM_BUFF_HEALINGRECEIVED:
			return &buffsPercent[BUFF_HEALINGRECEIVED];
		case CONDITION_PARAM_BUFF_AUTOATTACKDEALT:
			return &buffsPercent[BUFF_AUTOATTACKDEALT];
		case CONDITION_PARAM_BUFF_DAMAGEDEALT:
			return &buffsPercent[BUFF_DAMAGEDEALT];
		case CONDITION_PARAM_BUFF_DAMAGERECEIVED:
			return &buffsPercent[BUFF_DAMAGERECEIVED];
		default:
			return nullptr;
	}
}

bool ConditionAttributes::setParam(ConditionParam_t param, int32_t value) {
	const bool isCommonParam = ConditionGeneric::setParam(param, value);

	if (auto* attribute = findAttribute(param)) {
		*attribute = value;
		return true;
	}

	if (auto* attribute = findNonNegativeAttribute(param)) {
		*attribute = std::max<int32_t>(0, value);
		return true;
	}

	switch (param) {
		case CONDITION_PARAM_SKILL_MELEE:
			skills[SKILL_CLUB] = value;
			skills[SKILL_AXE] = value;
			skills[SKILL_SWORD] = value;
			return true;

		case CONDITION_PARAM_SKILL_MELEEPERCENT:
			skillsPercent[SKILL_CLUB] = value;
			skillsPercent[SKILL_AXE] = value;
			skillsPercent[SKILL_SWORD] = value;
			return true;

		case CONDITION_PARAM_DISABLE_DEFENSE:
			disableDefense = (value != 0);
			return true;

		case CONDITION_PARAM_CHARM_CHANCE_MODIFIER:
			charmChanceModifier = static_cast<int8_t>(value);
			return true;

		default:
			return isCommonParam;
	}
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
