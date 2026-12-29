/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/regeneration.hpp"

#include "config/configmanager.hpp"
#include "creatures/conditions/attribute_stream.hpp"
#include "creatures/players/player.hpp"
#include "enums/player_icons.hpp"
#include "kv/kv.hpp"
#include "map/spectators.hpp"
#include "server/network/protocol/protocolgame.hpp"

namespace {
	void sendStats(const std::shared_ptr<Creature> &creature) {
		if (const auto &player = creature->getPlayer()) {
			player->sendStats();
		}
	}

	void setManaShield(const std::shared_ptr<Creature> &creature, uint32_t value) {
		creature->setManaShield(value);
		creature->setMaxManaShield(value);
		sendStats(creature);
	}
} // namespace

/**
 *  ConditionRegeneration
 */

bool ConditionRegeneration::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	sendStats(creature);
	return true;
}

void ConditionRegeneration::endCondition(std::shared_ptr<Creature> creature) {
	sendStats(creature);
}

void ConditionRegeneration::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (refreshDuration(addCondition)) {
		const auto &conditionRegen = addCondition->static_self_cast<ConditionRegeneration>();

		healthTicks = conditionRegen->healthTicks;
		manaTicks = conditionRegen->manaTicks;

		healthGain = conditionRegen->healthGain;
		manaGain = conditionRegen->manaGain;
	}

	sendStats(creature);
}

bool ConditionRegeneration::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_HEALTHTICKS) {
		return propStream.read<uint32_t>(healthTicks);
	} else if (attr == CONDITIONATTR_HEALTHGAIN) {
		return propStream.read<uint32_t>(healthGain);
	} else if (attr == CONDITIONATTR_MANATICKS) {
		return propStream.read<uint32_t>(manaTicks);
	} else if (attr == CONDITIONATTR_MANAGAIN) {
		return propStream.read<uint32_t>(manaGain);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionRegeneration::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_HEALTHTICKS, healthTicks);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_HEALTHGAIN, healthGain);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_MANATICKS, manaTicks);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_MANAGAIN, manaGain);
}

bool ConditionRegeneration::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	internalHealthTicks += interval;
	internalManaTicks += interval;
	const auto &player = creature->getPlayer();
	int32_t dailyStreak = 0;
	if (player) {
		auto optStreak = player->kv()->scoped("daily-reward")->get("streak");
		if (optStreak) {
			dailyStreak = static_cast<int32_t>(optStreak->getNumber());
		}
	}
	if (creature->getZoneType() != ZONE_PROTECTION || dailyStreak >= DAILY_REWARD_HP_REGENERATION) {
		if (internalHealthTicks >= scaleTicks(creature, healthTicks)) {
			internalHealthTicks = 0;

			int32_t realHealthGain = creature->getHealth();
			if (creature->getZoneType() == ZONE_PROTECTION && dailyStreak >= DAILY_REWARD_DOUBLE_HP_REGENERATION) {
				creature->changeHealth(healthGain * 2); // Double regen from daily reward
			} else {
				creature->changeHealth(healthGain);
			}
			realHealthGain = creature->getHealth() - realHealthGain;

			if (isBuff && realHealthGain > 0) {
				if (player) {
					std::string healString = fmt::format("{} hitpoint{}.", realHealthGain, (realHealthGain != 1 ? "s" : ""));

					TextMessage message(MESSAGE_HEALED, "You were healed for " + healString);
					message.position = player->getPosition();
					message.primary.value = realHealthGain;
					message.primary.color = TEXTCOLOR_PASTELRED;
					player->sendTextMessage(message);

					auto spectators = Spectators().find<Player>(player->getPosition());
					spectators.erase(player);
					if (!spectators.empty()) {
						message.type = MESSAGE_HEALED_OTHERS;
						message.text = player->getName() + " was healed for " + healString;
						for (const auto &spectator : spectators) {
							spectator->getPlayer()->sendTextMessage(message);
						}
					}
				}
			}
		}
	}

	if (creature->getZoneType() != ZONE_PROTECTION || dailyStreak >= DAILY_REWARD_MP_REGENERATION) {
		if (internalManaTicks >= scaleTicks(creature, manaTicks)) {
			internalManaTicks = 0;
			if (creature->getZoneType() == ZONE_PROTECTION && dailyStreak >= DAILY_REWARD_DOUBLE_MP_REGENERATION) {
				creature->changeMana(manaGain * 2); // Double regen from daily reward
			} else {
				creature->changeMana(manaGain);
			}
		}
	}

	return ConditionGeneric::executeCondition(creature, interval);
}

bool ConditionRegeneration::setParam(ConditionParam_t param, int32_t value) {
	bool ret = ConditionGeneric::setParam(param, value);

	switch (param) {
		case CONDITION_PARAM_HEALTHGAIN:
			healthGain = value;
			return true;

		case CONDITION_PARAM_HEALTHTICKS:
			healthTicks = value;
			return true;

		case CONDITION_PARAM_MANAGAIN:
			manaGain = value;
			return true;

		case CONDITION_PARAM_MANATICKS:
			manaTicks = value;
			return true;

		default:
			return ret;
	}
}

uint32_t ConditionRegeneration::scaleTicks(const std::shared_ptr<Creature> &creature, uint32_t baseTicks) const {
	if (isBuff && creature->getPlayer()) {
		return baseTicks / g_configManager().getFloat(RATE_SPELL_COOLDOWN);
	}

	return baseTicks;
}

/**
 *  ConditionManaShield
 */

bool ConditionManaShield::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	setManaShield(creature, manaShield);

	return true;
}

void ConditionManaShield::endCondition(std::shared_ptr<Creature> creature) {
	setManaShield(creature, 0);
}

void ConditionManaShield::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	endCondition(creature);
	setTicks(addCondition->getTicks());

	const std::shared_ptr<ConditionManaShield> &conditionManaShield = addCondition->static_self_cast<ConditionManaShield>();

	manaShield = conditionManaShield->manaShield;
	setManaShield(creature, manaShield);
}

bool ConditionManaShield::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_MANASHIELD) {
		return propStream.read<uint32_t>(manaShield);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionManaShield::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_MANASHIELD, manaShield);
}

bool ConditionManaShield::setParam(ConditionParam_t param, int32_t value) {
	bool ret = Condition::setParam(param, value);

	switch (param) {
		case CONDITION_PARAM_MANASHIELD:
			manaShield = value;
			return true;
		default:
			return ret;
	}
}

std::unordered_set<PlayerIcon> ConditionManaShield::getIcons() const {
	auto icons = Condition::getIcons();
	if (manaShield != 0) {
		icons.insert(PlayerIcon::NewManaShield);
	} else {
		icons.insert(PlayerIcon::ManaShield);
	}
	return icons;
}

/**
 *  ConditionSoul
 */

void ConditionSoul::addCondition(std::shared_ptr<Creature>, const std::shared_ptr<Condition> addCondition) {
	if (refreshDuration(addCondition)) {
		const auto &conditionSoul = addCondition->static_self_cast<ConditionSoul>();

		soulTicks = conditionSoul->soulTicks;
		soulGain = conditionSoul->soulGain;
	}
}

bool ConditionSoul::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	if (attr == CONDITIONATTR_SOULGAIN) {
		return propStream.read<uint32_t>(soulGain);
	} else if (attr == CONDITIONATTR_SOULTICKS) {
		return propStream.read<uint32_t>(soulTicks);
	}
	return Condition::unserializeProp(attr, propStream);
}

void ConditionSoul::serialize(PropWriteStream &propWriteStream) {
	Condition::serialize(propWriteStream);

	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_SOULGAIN, soulGain);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_SOULTICKS, soulTicks);
}

bool ConditionSoul::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	internalSoulTicks += interval;

	if (const auto &player = creature->getPlayer()) {
		if (player->getZoneType() != ZONE_PROTECTION) {
			if (internalSoulTicks >= soulTicks) {
				internalSoulTicks = 0;
				player->changeSoul(soulGain);
			}
		}
	}

	return ConditionGeneric::executeCondition(creature, interval);
}

bool ConditionSoul::setParam(ConditionParam_t param, int32_t value) {
	bool ret = ConditionGeneric::setParam(param, value);
	switch (param) {
		case CONDITION_PARAM_SOULGAIN:
			soulGain = value;
			return true;

		case CONDITION_PARAM_SOULTICKS:
			soulTicks = value;
			return true;

		default:
			return ret;
	}
}
