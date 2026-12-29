/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/appearance.hpp"

#include "config/configmanager.hpp"
#include "creatures/conditions/attribute_stream.hpp"
#include "creatures/creature.hpp"
#include "creatures/monsters/monsters.hpp"
#include "game/game.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

/**
 *  ConditionInvisible
 */

bool ConditionInvisible::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	g_game().internalCreatureChangeVisible(creature, false);
	return true;
}

void ConditionInvisible::endCondition(std::shared_ptr<Creature> creature) {
	if (!creature->isInvisible()) {
		g_game().internalCreatureChangeVisible(creature, true);
	}
}

/**
 * ConditionOutfit
 */

void ConditionOutfit::setOutfit(const Outfit_t &newOutfit) {
	this->outfit = newOutfit;
}

void ConditionOutfit::setLazyMonsterOutfit(const std::string &monsterName) {
	this->monsterName = monsterName;
}

bool ConditionOutfit::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_OUTFIT) {
		return propStream.read<Outfit_t>(outfit);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionOutfit::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	writeAttribute<Outfit_t>(propWriteStream, CONDITIONATTR_OUTFIT, outfit);
}

bool ConditionOutfit::startCondition(std::shared_ptr<Creature> creature) {
	if (g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS) && outfit.lookType != 0 && !g_game().isLookTypeRegistered(outfit.lookType)) {
		g_logger().warn("[ConditionOutfit::startCondition] An unregistered creature looktype type with id '{}' was blocked to prevent client crash.", outfit.lookType);
		return false;
	}

	if ((outfit.lookType == 0 && outfit.lookTypeEx == 0) && !monsterName.empty()) {
		const auto &monsterType = g_monsters().getMonsterType(monsterName);
		if (monsterType) {
			setOutfit(monsterType->info.outfit);
		} else {
			g_logger().error("[ConditionOutfit::startCondition] Monster {} does not exist", monsterName);
			return false;
		}
	}

	if (!Condition::startCondition(creature)) {
		return false;
	}

	g_game().internalCreatureChangeOutfit(creature, outfit);
	return true;
}

void ConditionOutfit::endCondition(std::shared_ptr<Creature> creature) {
	g_game().internalCreatureChangeOutfit(creature, creature->getDefaultOutfit());
}

void ConditionOutfit::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (conditionType != addCondition->getType()) {
		return;
	}

	const auto &conditionOutfit = addCondition->static_self_cast<ConditionOutfit>();
	const auto newLookType = conditionOutfit->outfit.lookType;
	if (g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS) && newLookType != 0 && !g_game().isLookTypeRegistered(newLookType)) {
		g_logger().warn("[ConditionOutfit::addCondition] An unregistered creature looktype type with id '{}' was blocked to prevent client crash.", newLookType);
		return;
	}

	auto newOutfit = conditionOutfit->outfit;
	// An empty outfit only refreshes the duration.
	bool changesOutfit = newOutfit.lookType != 0 || newOutfit.lookTypeEx != 0;
	if (!conditionOutfit->monsterName.empty() && conditionOutfit->monsterName != monsterName) {
		const auto &monsterType = g_monsters().getMonsterType(conditionOutfit->monsterName);
		if (!monsterType) {
			g_logger().error("[ConditionOutfit::addCondition] - Monster {} does not exist", conditionOutfit->monsterName);
			return;
		}
		newOutfit = monsterType->info.outfit;
		changesOutfit = true;
	}

	if (refreshDuration(addCondition)) {
		if (changesOutfit) {
			setOutfit(newOutfit);
			setLazyMonsterOutfit(conditionOutfit->monsterName);
		}

		g_game().internalCreatureChangeOutfit(creature, outfit);
	}
}

/**
 *  ConditionLight
 */

ConditionLight::ConditionLight(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, uint8_t initLightlevel, uint8_t initLightcolor) :
	CloneableCondition(initId, initType, initTicks, initBuff, initSubId), lightInfo(initLightlevel, initLightcolor) { }

bool ConditionLight::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	internalLightTicks = 0;
	lightChangeInterval = ticks / std::max<uint8_t>(1, lightInfo.level);
	creature->setCreatureLight(lightInfo);
	g_game().changeLight(creature);
	return true;
}

bool ConditionLight::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	// A permanent light does not dim.
	if (ticks == -1) {
		return Condition::executeCondition(creature, interval);
	}

	internalLightTicks += interval;

	if (internalLightTicks >= lightChangeInterval) {
		internalLightTicks = 0;
		LightInfo creatureLightInfo = creature->getCreatureLight();

		if (creatureLightInfo.level > 0) {
			--creatureLightInfo.level;
			creature->setCreatureLight(creatureLightInfo);
			g_game().changeLight(creature);
		}
	}

	return Condition::executeCondition(creature, interval);
}

void ConditionLight::endCondition(std::shared_ptr<Creature> creature) {
	creature->setNormalCreatureLight();
	g_game().changeLight(creature);
}

void ConditionLight::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> condition) {
	if (refreshDuration(condition)) {
		const auto &conditionLight = condition->static_self_cast<ConditionLight>();
		lightInfo.level = conditionLight->lightInfo.level;
		lightInfo.color = conditionLight->lightInfo.color;
		lightChangeInterval = ticks / std::max<uint8_t>(1, lightInfo.level);
		internalLightTicks = 0;
		creature->setCreatureLight(lightInfo);
		g_game().changeLight(creature);
	}
}

bool ConditionLight::setParam(ConditionParam_t param, int32_t value) {
	bool ret = Condition::setParam(param, value);
	if (ret) {
		return false;
	}

	switch (param) {
		case CONDITION_PARAM_LIGHT_LEVEL: {
			if (value < 1) {
				g_logger().warn("[ConditionLight::setParam] Trying to set invalid light value: '{}', defaulting to 1.", value);
			}
			lightInfo.level = std::max<uint8_t>(1, static_cast<uint8_t>(value));
			return true;
		}

		case CONDITION_PARAM_LIGHT_COLOR:
			lightInfo.color = value;
			return true;

		default:
			return false;
	}
}

bool ConditionLight::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_LIGHTCOLOR) {
		uint32_t value;
		if (!propStream.read<uint32_t>(value)) {
			return false;
		}

		lightInfo.color = value;
		return true;
	} else if (attr == CONDITIONATTR_LIGHTLEVEL) {
		uint32_t value;
		if (!propStream.read<uint32_t>(value)) {
			return false;
		}

		lightInfo.level = value;
		return true;
	} else if (attr == CONDITIONATTR_LIGHTTICKS) {
		return propStream.read<uint32_t>(internalLightTicks);
	} else if (attr == CONDITIONATTR_LIGHTINTERVAL) {
		return propStream.read<uint32_t>(lightChangeInterval);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionLight::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	// TODO: color and level could be serialized as 8-bit if we can retain backwards
	// compatibility, but perhaps we should keep it like this in case they increase
	// in the future...
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_LIGHTCOLOR, lightInfo.color);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_LIGHTLEVEL, lightInfo.level);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_LIGHTTICKS, internalLightTicks);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_LIGHTINTERVAL, lightChangeInterval);
}
