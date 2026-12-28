/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/speed.hpp"

#include "creatures/players/imbuements/imbuements.hpp"
#include "creatures/players/player.hpp"
#include "enums/player_icons.hpp"
#include "game/game.hpp"
#include "io/fileloader.hpp"
#include "server/network/protocol/protocolgame.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

namespace {
	struct VibrancyData {
		uint8_t removeChance = 0;
		bool pvpDeflect = false;
	};

	struct ConditionOwnerContext {
		std::shared_ptr<Player> player;
		std::shared_ptr<Creature> creature;
	};

	VibrancyData getVibrancyData(const std::shared_ptr<Item> &item) {
		VibrancyData data;
		if (!item) {
			return data;
		}

		const uint8_t slots = item->getImbuementSlot();
		for (uint8_t slot = 0; slot < slots; ++slot) {
			ImbuementInfo info;
			if (!item->getImbuementInfo(slot, &info) || !info.imbuement) {
				continue;
			}

			if (info.imbuement->getCategory() != IMBUEMENT_PARALYSIS_DEFLECTION) {
				continue;
			}

			uint8_t chance = info.imbuement->paralysisRemoveChance;
			if (chance == 0) {
				switch (info.imbuement->getBaseID()) {
					case 1:
						chance = 15;
						break;
					case 2:
						chance = 25;
						break;
					case 3:
						chance = 50;
						break;
					default:
						break;
				}
			}

			data.removeChance = std::max<uint8_t>(data.removeChance, chance);
			data.pvpDeflect = data.pvpDeflect || info.imbuement->pvpParalysisDeflect;
		}

		return data;
	}

	ConditionOwnerContext resolveConditionOwner(uint32_t owner) {
		ConditionOwnerContext context;
		if (owner == 0) {
			return context;
		}

		context.player = g_game().getPlayerByGUID(owner);
		context.creature = context.player ? context.player->getCreature() : g_game().getCreatureByID(owner);

		if (!context.player && context.creature) {
			context.player = context.creature->getPlayer();
		}

		return context;
	}

	bool handleParalyzeVibrancy(
		const std::shared_ptr<Creature> &creature,
		const std::shared_ptr<Player> &targetPlayer,
		const std::shared_ptr<Condition> &addCondition,
		uint32_t owner
	) {
		if (!creature || !targetPlayer) {
			return false;
		}

		const auto targetVibrancy = getVibrancyData(targetPlayer->getInventoryItem(CONST_SLOT_FEET));
		if (targetVibrancy.removeChance == 0 && !targetVibrancy.pvpDeflect) {
			return false;
		}

		const auto attackerContext = resolveConditionOwner(owner);

		if (targetVibrancy.pvpDeflect && attackerContext.player) {
			const auto attackerVibrancy = getVibrancyData(attackerContext.player->getInventoryItem(CONST_SLOT_FEET));
			if (!attackerVibrancy.pvpDeflect && attackerContext.creature) {
				auto reflected = addCondition->clone();
				if (reflected) {
					reflected->setParam(CONDITION_PARAM_OWNER, 0); // avoid ping-pong
					attackerContext.creature->addCondition(reflected);
				}
			}
		}

		if (targetVibrancy.removeChance > 0 && uniform_random(1, 100) <= targetVibrancy.removeChance) {
			creature->removeCondition(CONDITION_PARALYZE);

			TextMessage message(MESSAGE_EVENT_ADVANCE, "You are unparalyzed by vibrancy.");
			targetPlayer->sendTextMessage(message);
			return true;
		}

		if (targetVibrancy.pvpDeflect && attackerContext.player) {
			return true;
		}

		return false;
	}
} // namespace

/**
 *  ConditionSpeed
 */

void ConditionSpeed::setFormulaVars(float NewMina, float NewMinb, float NewMaxa, float NewMaxb) {
	this->mina = NewMina;
	this->minb = NewMinb;
	this->maxa = NewMaxa;
	this->maxb = NewMaxb;
}

void ConditionSpeed::getFormulaValues(int32_t var, int32_t &min, int32_t &max) const {
	int32_t difference = var - 40;
	min = mina * difference + minb;
	max = maxa * difference + maxb;
}

bool ConditionSpeed::setParam(ConditionParam_t param, int32_t value) {
	Condition::setParam(param, value);
	if (param == CONDITION_PARAM_OWNER) {
		return true;
	}
	if (param != CONDITION_PARAM_SPEED) {
		return false;
	}

	speedDelta = value;

	if (value > 0) {
		conditionType = CONDITION_HASTE;
	} else {
		conditionType = CONDITION_PARALYZE;
	}
	return true;
}

bool ConditionSpeed::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_SPEEDDELTA) {
		return propStream.read<int32_t>(speedDelta);
	} else if (attr == CONDITIONATTR_OWNER) {
		return propStream.read<uint32_t>(owner);
	} else if (attr == CONDITIONATTR_FORMULA_MINA) {
		return propStream.read<float>(mina);
	} else if (attr == CONDITIONATTR_FORMULA_MINB) {
		return propStream.read<float>(minb);
	} else if (attr == CONDITIONATTR_FORMULA_MAXA) {
		return propStream.read<float>(maxa);
	} else if (attr == CONDITIONATTR_FORMULA_MAXB) {
		return propStream.read<float>(maxb);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionSpeed::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	propWriteStream.write<uint8_t>(CONDITIONATTR_SPEEDDELTA);
	propWriteStream.write<int32_t>(speedDelta);

	propWriteStream.write<uint8_t>(CONDITIONATTR_FORMULA_MINA);
	propWriteStream.write<float>(mina);

	propWriteStream.write<uint8_t>(CONDITIONATTR_FORMULA_MINB);
	propWriteStream.write<float>(minb);

	propWriteStream.write<uint8_t>(CONDITIONATTR_FORMULA_MAXA);
	propWriteStream.write<float>(maxa);

	propWriteStream.write<uint8_t>(CONDITIONATTR_FORMULA_MAXB);
	propWriteStream.write<float>(maxb);

	if (owner != 0) {
		propWriteStream.write<uint8_t>(CONDITIONATTR_OWNER);
		propWriteStream.write<uint32_t>(owner);
	}
}

ConditionSpeed::ConditionSpeed(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, int32_t initChangeSpeed) :
	Condition(initId, initType, initTicks, initBuff, initSubId), speedDelta(initChangeSpeed) { }

bool ConditionSpeed::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	if (speedDelta == 0) {
		int32_t min;
		int32_t max;
		auto baseSpeed = creature->getBaseSpeed();
		getFormulaValues(baseSpeed, min, max);
		speedDelta = uniform_random(min, max) - baseSpeed;
		if (conditionType == CONDITION_PARALYZE && speedDelta < 40 - baseSpeed) {
			speedDelta = 40 - baseSpeed;
		}
	}

	g_game().changeSpeed(creature, speedDelta);
	return true;
}

bool ConditionSpeed::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	return Condition::executeCondition(creature, interval);
}

void ConditionSpeed::endCondition(std::shared_ptr<Creature> creature) {
	g_game().changeSpeed(creature, -speedDelta);
}

void ConditionSpeed::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (conditionType != addCondition->getType()) {
		return;
	}

	// /////////Imbuement Vibrancy/////////
	// Tibia-like Vibrancy behaviour:
	// - Triggers on additional paralyse attempts (this method is called when refreshing an existing paralyse).
	// - Chance (15/25/50) to cancel the INITIAL paralyse when receiving a NEW paralyse attempt (PvE & PvP).
	// - In PvP only: additional paralyse attempts are deflected/repelled back to the aggressor (no ping-pong if aggressor also has Vibrancy).
	if (conditionType == CONDITION_PARALYZE) {
		const auto targetPlayer = creature ? creature->getPlayer() : nullptr;
		const auto &incomingSpeed = addCondition->static_self_cast<ConditionSpeed>();

		if (targetPlayer && handleParalyzeVibrancy(creature, targetPlayer, addCondition, incomingSpeed->owner)) {
			return;
		}
	}

	if (ticks == -1 && addCondition->getTicks() > 0) {
		return;
	}

	setTicks(addCondition->getTicks());

	const auto &conditionSpeed = addCondition->static_self_cast<ConditionSpeed>();
	int32_t oldSpeedDelta = speedDelta;
	speedDelta = conditionSpeed->speedDelta;
	mina = conditionSpeed->mina;
	maxa = conditionSpeed->maxa;
	minb = conditionSpeed->minb;
	maxb = conditionSpeed->maxb;

	if (speedDelta == 0) {
		int32_t min;
		int32_t max;
		auto baseSpeed = creature->getBaseSpeed();
		getFormulaValues(baseSpeed, min, max);
		speedDelta = uniform_random(min, max) - baseSpeed;

		if (conditionType == CONDITION_PARALYZE && speedDelta < 40 - baseSpeed) {
			speedDelta = 40 - baseSpeed;
		}
	}

	int32_t newSpeedChange = (speedDelta - oldSpeedDelta);
	if (newSpeedChange != 0) {
		g_game().changeSpeed(creature, newSpeedChange);
	}
}

std::unordered_set<PlayerIcon> ConditionSpeed::getIcons() const {
	auto icons = Condition::getIcons();
	switch (conditionType) {
		case CONDITION_HASTE:
			icons.insert(PlayerIcon::Haste);
			break;

		case CONDITION_PARALYZE:
			icons.insert(PlayerIcon::Paralyze);
			break;

		default:
			break;
	}
	return icons;
}

std::shared_ptr<Condition> ConditionSpeed::clone() const {
	return std::make_shared<ConditionSpeed>(*this);
}
