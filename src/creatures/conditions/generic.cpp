/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/generic.hpp"

#include "creatures/players/player.hpp"
#include "enums/player_icons.hpp"
#include "game/game.hpp"

/**
 *  ConditionGeneric
 */

ConditionGeneric::ConditionGeneric(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, bool isPersistent) :
	Condition(initId, initType, initTicks, initBuff, initSubId, isPersistent) { }

bool ConditionGeneric::startCondition(std::shared_ptr<Creature> creature) {
	return Condition::startCondition(creature);
}

bool ConditionGeneric::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	return Condition::executeCondition(creature, interval);
}

void ConditionGeneric::endCondition(std::shared_ptr<Creature>) {
	//
}

void ConditionGeneric::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (updateCondition(addCondition)) {
		setTicks(addCondition->getTicks());

		if (creature && addSound != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(creature->getPosition(), addSound, creature);
		}
	}
}

std::unordered_set<PlayerIcon> ConditionGeneric::getIcons() const {
	auto icons = Condition::getIcons();

	switch (conditionType) {
		case CONDITION_INFIGHT:
			icons.insert(PlayerIcon::Swords);
			break;

		case CONDITION_DRUNK:
			icons.insert(PlayerIcon::Drunk);
			break;

		case CONDITION_ROOTED:
			icons.insert(PlayerIcon::Rooted);
			break;

		case CONDITION_LESSERHEX:
			icons.insert(PlayerIcon::LesserHex);
			break;

		case CONDITION_INTENSEHEX:
			icons.insert(PlayerIcon::IntenseHex);
			break;

		case CONDITION_GREATERHEX:
			icons.insert(PlayerIcon::GreaterHex);
			break;

		case CONDITION_POWERLESS:
			icons.insert(PlayerIcon::Powerless);
			break;

		case CONDITION_MENTOROTHER:
			icons.insert(PlayerIcon::MentorOther);
			break;

		case CONDITION_GOSHNARTAINT:
			switch (subId) {
				case 1:
					icons.insert(PlayerIcon::GoshnarTaint1);
					break;
				case 2:
					icons.insert(PlayerIcon::GoshnarTaint2);
					break;
				case 3:
					icons.insert(PlayerIcon::GoshnarTaint3);
					break;
				case 4:
					icons.insert(PlayerIcon::GoshnarTaint4);
					break;
				case 5:
					icons.insert(PlayerIcon::GoshnarTaint5);
					break;
				default:
					break;
			}
		default:
			break;
	}

	return icons;
}

std::shared_ptr<Condition> ConditionGeneric::clone() const {
	return std::make_shared<ConditionGeneric>(*this);
}

/**
 * @class ConditionSerene
 * @brief Represents the "Serene" condition used by Monk vocation players.
 *
 * Applies a visual serenity effect to the player when active.
 * - On start: sends serenity state ON to client.
 * - On end: sends serenity state OFF.
 * - On add: updates duration and optionally plays a sound.
 */
ConditionSerene::ConditionSerene(ConditionId_t initId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId, bool isPersistent) :
	Condition(initId, initType, initTicks, initBuff, initSubId, isPersistent) { }

bool ConditionSerene::startCondition(std::shared_ptr<Creature> creature) {
	if (const auto &player = creature->getPlayer()) {
		player->sendMonkData(MonkData_t::Serenity, 0x01);
	}
	return Condition::startCondition(creature);
}

bool ConditionSerene::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	return Condition::executeCondition(creature, interval);
}

void ConditionSerene::endCondition(std::shared_ptr<Creature> creature) {
	if (const auto &player = creature->getPlayer()) {
		player->sendMonkData(MonkData_t::Serenity, 0x00);
	}
}

void ConditionSerene::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (updateCondition(addCondition)) {
		setTicks(addCondition->getTicks());

		if (creature && addSound != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(creature->getPosition(), addSound, creature);
		}
	}
}

std::shared_ptr<Condition> ConditionSerene::clone() const {
	return std::make_shared<ConditionSerene>(*this);
}
