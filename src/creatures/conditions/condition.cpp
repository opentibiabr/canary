/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"

#include "creatures/conditions/attribute_stream.hpp"
#include "creatures/creature.hpp"
#include "enums/player_icons.hpp"
#include "game/game.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
#endif

/**
 *  Condition
 */

bool Condition::setParam(ConditionParam_t param, int32_t value) {
	switch (param) {
		case CONDITION_PARAM_TICKS: {
			ticks = value;
			return true;
		}

		case CONDITION_PARAM_OWNER:
			owner = static_cast<uint32_t>(value);
			return true;
		case CONDITION_PARAM_DRAIN_BODY: {
			drainBodyStage = static_cast<uint8_t>(std::clamp<int32_t>(value, 0, std::numeric_limits<uint8_t>::max()));
			return true;
		}

		case CONDITION_PARAM_BUFF_SPELL: {
			isBuff = (value != 0);
			return true;
		}

		case CONDITION_PARAM_SUBID: {
			subId = value;
			return true;
		}

		case CONDITION_PARAM_SOUND_TICK: {
			tickSound = static_cast<SoundEffect_t>(value);
			return true;
		}

		case CONDITION_PARAM_SOUND_ADD: {
			addSound = static_cast<SoundEffect_t>(value);
			return true;
		}

		default: {
			return false;
		}
	}
}

bool Condition::setPositionParam(ConditionParam_t param, const Position &pos) {
	return false;
}

bool Condition::unserialize(PropStream &propStream) {
	uint8_t attr_type;
	while (propStream.read<uint8_t>(attr_type) && attr_type != CONDITIONATTR_END) {
		if (!unserializeProp(static_cast<ConditionAttr_t>(attr_type), propStream)) {
			return false;
		}
	}
	return true;
}

bool Condition::unserializeProp(ConditionAttr_t attr, PropStream &propStream) {
	switch (attr) {
		case CONDITIONATTR_TYPE: {
			int32_t value;
			if (!propStream.read<int32_t>(value)) {
				return false;
			}

			conditionType = static_cast<ConditionType_t>(value);
			return true;
		}

		case CONDITIONATTR_ID: {
			int32_t value;
			if (!propStream.read<int32_t>(value)) {
				return false;
			}

			id = static_cast<ConditionId_t>(value);
			return true;
		}

		case CONDITIONATTR_TICKS: {
			return propStream.read<int32_t>(ticks);
		}

		case CONDITIONATTR_ISBUFF: {
			uint8_t value;
			if (!propStream.read<uint8_t>(value)) {
				return false;
			}

			isBuff = (value != 0);
			return true;
		}

		case CONDITIONATTR_SUBID: {
			return propStream.read<uint32_t>(subId);
		}

		case CONDITIONATTR_TICKSOUND: {
			uint16_t value;
			if (!propStream.read<uint16_t>(value)) {
				return false;
			}

			tickSound = static_cast<SoundEffect_t>(value);
			return true;
		}

		case CONDITIONATTR_ADDSOUND: {
			uint16_t value;
			if (!propStream.read<uint16_t>(value)) {
				return false;
			}

			addSound = static_cast<SoundEffect_t>(value);
			return true;
		}

		case CONDITIONATTR_PERSISTENT: {
			bool value = false;
			if (!propStream.read<bool>(value)) {
				return false;
			}

			m_isPersistent = value;
			return true;
		}

		case CONDITIONATTR_END:
			return true;

		default:
			return false;
	}
}

void Condition::serialize(PropWriteStream &propWriteStream) {
	writeAttribute<int8_t>(propWriteStream, CONDITIONATTR_TYPE, conditionType);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_ID, id);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_TICKS, ticks);
	writeAttribute<uint8_t>(propWriteStream, CONDITIONATTR_ISBUFF, isBuff);
	writeAttribute<uint32_t>(propWriteStream, CONDITIONATTR_SUBID, subId);
	writeAttribute<uint16_t>(propWriteStream, CONDITIONATTR_TICKSOUND, static_cast<uint16_t>(tickSound));
	writeAttribute<uint16_t>(propWriteStream, CONDITIONATTR_ADDSOUND, static_cast<uint16_t>(addSound));
	writeAttribute<bool>(propWriteStream, CONDITIONATTR_PERSISTENT, m_isPersistent);
}

void Condition::setTicks(int32_t newTicks) {
	ticks = newTicks;
	endTime = ticks == -1 ? std::numeric_limits<int64_t>::max() : ticks + OTSYS_TIME();
}

bool Condition::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	if (ticks == -1) {
		return true;
	}

	// Not using set ticks here since it would reset endTime
	ticks = std::max<int32_t>(0, ticks - interval);
	if (getEndTime() < OTSYS_TIME()) {
		return false;
	}

	if (creature && tickSound != SoundEffect_t::SILENCE) {
		g_game().sendSingleSoundEffect(creature->getPosition(), tickSound, creature);
	}

	return true;
}

Condition::Condition(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, bool isPersistent) :
	endTime(initTicks == -1 ? std::numeric_limits<int64_t>::max() : 0),
	subId(initSubId), ticks(initTicks), conditionType(initType), id(initId), isBuff(initBuff), m_isPersistent(isPersistent) { }

bool Condition::startCondition(std::shared_ptr<Creature>) {
	if (ticks > 0 || ticks == -1) {
		setTicks(ticks);
	}
	return true;
}

void Condition::endCondition(std::shared_ptr<Creature>) { }

bool Condition::isPersistent() const {
	if (m_isPersistent) {
		g_logger().debug("Condition {} is persistent", conditionType);
		return true;
	}
	if (ticks == -1) {
		return false;
	}

	if (!(id == CONDITIONID_DEFAULT || id == CONDITIONID_COMBAT)) {
		return false;
	}

	return true;
}

bool Condition::isRemovableOnDeath() const {
	if (m_isPersistent) {
		return false;
	}

	if (ticks == -1) {
		return false;
	}

	static const std::unordered_set<ConditionType_t> nonRemovableConditions = {
		CONDITION_SPELLCOOLDOWN,
		CONDITION_SPELLGROUPCOOLDOWN,
		CONDITION_MUTED,
		CONDITION_GOSHNARTAINT
	};

	if (nonRemovableConditions.find(conditionType) != nonRemovableConditions.end()) {
		return false;
	}

	return true;
}

std::unordered_set<PlayerIcon> Condition::getIcons() const {
	std::unordered_set<PlayerIcon> icons;
	if (isBuff) {
		icons.insert(PlayerIcon::PartyBuff);
	}

	return icons;
}

ConditionId_t Condition::getId() const {
	return id;
}

uint32_t Condition::getSubId() const {
	return subId;
}

ConditionType_t Condition::getType() const {
	return conditionType;
}

void Condition::setType(ConditionType_t type) {
	conditionType = type;
}

int64_t Condition::getEndTime() const {
	return endTime;
}

int32_t Condition::getTicks() const {
	return ticks;
}

bool Condition::updateCondition(const std::shared_ptr<Condition> &addCondition) {
	if (conditionType != addCondition->getType()) {
		return false;
	}

	if (ticks == -1 && addCondition->getTicks() > 0) {
		return false;
	}

	if (addCondition->getTicks() >= 0 && getEndTime() > (OTSYS_TIME() + addCondition->getTicks())) {
		return false;
	}

	return true;
}

bool Condition::refreshDuration(const std::shared_ptr<Condition> &newCondition) {
	if (!updateCondition(newCondition)) {
		return false;
	}

	setTicks(newCondition->getTicks());
	return true;
}
