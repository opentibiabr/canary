/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/player_conditions.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_rules.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <string>
#endif

void PlayerConditions::entered(ConditionType_t type) const {
	if (type == CONDITION_PARALYZE) {
		m_player.updateParalyzeWalkExhaust();
	} else if (type == CONDITION_OUTFIT && m_player.isMounted()) {
		m_player.dismount();
		m_player.wasMounted = true;
	}
	m_player.sendIcons();
}

void PlayerConditions::left(ConditionType_t type) const {
	if (type == CONDITION_INFIGHT && !m_player.conditions.contains(type)) {
		leaveFight();
	} else if (type == CONDITION_OUTFIT && m_player.wasMounted) {
		m_player.toggleMount(true);
	}
	m_player.sendIcons();
}

void PlayerConditions::leaveFight() const {
	m_player.onIdleStatus();
	const bool staysLocked = m_player.pzLockOnlyUntil > OTSYS_TIME();
	m_player.pzLocked = staysLocked;
	if (!staysLocked) {
		m_player.pzLockOnlyUntil = 0;
	}
	m_player.clearAttacked();
	m_player.sendOpenPvpSituations();
	if (staysLocked) {
		return;
	}
	// Red and black skulls have their own time.
	if (const auto skull = m_player.getSkull(); skull != SKULL_RED && skull != SKULL_BLACK) {
		m_player.setSkull(SKULL_NONE);
	}
}

void PlayerConditions::inflicted(ConditionType_t type) const {
	if (type == CONDITION_PARALYZE) {
		m_player.updateParalyzeWalkExhaust();
	}
	if (IsConditionSuppressible(type)) {
		m_player.updateLastConditionTime(type);
	}
	if (const auto &rule = conditions::ruleOf(type); rule.toldWhenInflicted) {
		m_player.sendTextMessage(MESSAGE_FAILURE, fmt::format("You are {}.", rule.feeling));
	}
}

void PlayerConditions::cleansed(ConditionType_t type) const {
	if (const auto &rule = conditions::ruleOf(type); rule.canBeCleansed) {
		m_player.sendTextMessage(MESSAGE_PARTY, fmt::format("You are no longer {}. (cleanse charm)", rule.feeling));
	}
}

void PlayerConditions::dispel(const std::shared_ptr<Condition> &condition) const {
	if (!condition) {
		return;
	}
	// The source of a condition given by an item is its slot.
	if (const auto source = condition->getId(); source > 0) {
		strainItem(static_cast<uint8_t>(source));
		return;
	}
	// A busy player keeps it until about the next action. Paralysis never waits.
	if (condition->getType() != CONDITION_PARALYZE && !m_player.canDoAction()) {
		const uint32_t wait = m_player.getNextActionTime();
		if (const auto wholeTurns = static_cast<int32_t>(wait - wait % EVENT_CREATURE_THINK_INTERVAL); wholeTurns >= 0) {
			condition->setDuration(wholeTurns);
			return;
		}
	}
	m_player.removeCondition(condition);
}

void PlayerConditions::strainItem(uint8_t slot) const {
	constexpr int32_t breakChance = 25;
	if (g_game().getWorldType() != WORLD_TYPE_PVP_ENFORCED) {
		return;
	}
	if (const auto item = m_player.getInventoryItem(static_cast<Slots_t>(slot)); item && uniform_random(1, 100) <= breakChance) {
		g_game().internalRemoveItem(item);
	}
}

void PlayerConditions::followVocation() const {
	const auto &vocation = m_player.vocation;
	if (!vocation) {
		return;
	}
	if (const auto regeneration = m_player.getCondition(CONDITION_REGENERATION, CONDITIONID_DEFAULT)) {
		regeneration->setRegeneration({
			.health = vocation->getHealthGainAmount(),
			.healthInterval = vocation->getHealthGainTicks(),
			.mana = vocation->getManaGainAmount(),
			.manaInterval = vocation->getManaGainTicks(),
		});
	}
}

void PlayerConditions::mute() const {
	uint32_t &nextOffense = Player::muteCountMap.try_emplace(m_player.getGUID(), 1).first->second;
	const uint32_t offense = nextOffense++;
	const uint32_t seconds = 5 * offense * offense;
	m_player.addCondition(Condition::create(CONDITIONID_DEFAULT, CONDITION_MUTED, static_cast<int32_t>(seconds * 1000)));
	m_player.sendTextMessage(MESSAGE_FAILURE, fmt::format("You are muted for {} seconds.", seconds));
}

uint32_t PlayerConditions::mutedSeconds() const {
	if (m_player.hasFlag(PlayerFlags_t::CannotBeMuted)) {
		return 0;
	}
	return static_cast<uint32_t>(m_player.conditions.longestDuration(CONDITION_MUTED)) / 1000;
}
