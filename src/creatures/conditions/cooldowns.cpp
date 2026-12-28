/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/cooldowns.hpp"

#include "creatures/players/player.hpp"

bool ConditionCooldown::startCondition(std::shared_ptr<Creature> creature) {
	if (!Condition::startCondition(creature)) {
		return false;
	}

	notifyPlayer(creature);
	return true;
}

void ConditionCooldown::addCondition(std::shared_ptr<Creature> creature, const std::shared_ptr<Condition> addCondition) {
	if (refreshDuration(addCondition)) {
		notifyPlayer(creature);
	}
}

void ConditionCooldown::notifyPlayer(const std::shared_ptr<Creature> &creature) const {
	if (subId == 0 || ticks <= 0) {
		return;
	}

	if (const auto &player = creature->getPlayer()) {
		sendCooldown(player);
	}
}

void ConditionSpellCooldown::sendCooldown(const std::shared_ptr<Player> &player) const {
	player->sendSpellCooldown(subId, ticks);
}

void ConditionSpellGroupCooldown::sendCooldown(const std::shared_ptr<Player> &player) const {
	player->sendSpellGroupCooldown(static_cast<SpellGroup_t>(subId), ticks);
}
