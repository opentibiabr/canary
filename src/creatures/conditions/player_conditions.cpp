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
#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "io/iobestiary.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <string>
	#include <fmt/format.h>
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
	m_player.m_conditionProtection.received(type, OTSYS_TIME());
	if (const auto &rule = conditions::ruleOf(type); rule.toldWhenInflicted) {
		m_player.sendTextMessage(MESSAGE_FAILURE, fmt::format("You are {}.", rule.feeling));
	}
}

std::vector<std::shared_ptr<Condition>> PlayerConditions::cleansable() const {
	return m_player.conditions.allCleansable(m_player);
}

void PlayerConditions::cleanse(ConditionType_t type) const {
	const auto cleanseOne = [this, until = OTSYS_TIME() + int64_t { 11000 }](ConditionType_t one) {
		m_player.removeCondition(one);
		m_player.m_conditionProtection.protectUntil(one, until);
	};
	if (conditions::isHex(type)) {
		std::ranges::for_each(conditions::hexLevels, cleanseOne);
	} else {
		cleanseOne(type);
	}
}

bool PlayerConditions::cleanseAttackOf(const Monster &monster) const {
	const uint16_t race = m_player.parseRacebyCharm(CHARM_CLEANSE);
	const auto &monsterType = monster.getMonsterType();
	if (race == 0 || !monsterType || monsterType->info.raceid != race) {
		return false;
	}
	if (const auto &master = monster.getMaster(); master && master->getPlayer()) {
		return false;
	}
	const auto candidates = cleansable();
	if (candidates.empty()) {
		return false;
	}
	const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_CLEANSE);
	if (!charm || charm->chance[m_player.getCharmTier(CHARM_CLEANSE)] < uniform_random(1, 10000) / 100.0) {
		return false;
	}

	const auto type = candidates[uniform_random(0, static_cast<int32_t>(candidates.size()) - 1)]->getType();
	cleanse(type);
	if (!charm->cancelMessage.empty()) {
		m_player.sendTextMessage(MESSAGE_PARTY, fmt::format("You are no longer {}. (cleanse charm)", conditions::ruleOf(type).feeling));
	}
	return true;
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

std::optional<uint32_t> PlayerConditions::regenerateAsleep(uint32_t seconds) const {
	constexpr int32_t secondsForGain = 30;
	const auto regeneration = m_player.getCondition(CONDITION_REGENERATION, CONDITIONID_DEFAULT);
	if (!regeneration) {
		return std::nullopt;
	}
	if (regeneration->isPermanent()) {
		return seconds / secondsForGain;
	}

	const int32_t available = regeneration->getDuration();
	const auto gains = static_cast<uint32_t>(std::min(available / 1000, static_cast<int32_t>(seconds)) / secondsForGain);
	const auto rest = static_cast<int32_t>(static_cast<uint32_t>(available) - gains * secondsForGain * 1000);
	if (rest > 0) {
		regeneration->setDuration(rest);
	} else {
		m_player.removeCondition(regeneration);
	}
	return gains;
}

void PlayerConditions::passOfflineTime(int32_t milliseconds) const {
	for (const auto &condition : m_player.conditions.all()) {
		if (!conditions::ruleOf(condition->getType()).passesOffline || condition->getDuration() <= 0) {
			continue;
		}
		const int32_t rest = condition->getDuration() - milliseconds;
		condition->setDuration(rest);
		if (rest <= 0) {
			m_player.removeCondition(condition);
		}
	}
}

void PlayerConditions::startItemStates(ConditionId_t source, const Abilities &abilities) const {
	const auto start = [this, source](ConditionType_t type) {
		m_player.addCondition(Condition::create(type, { .source = source, .duration = -1 }));
	};
	if (abilities.invisible) {
		start(CONDITION_INVISIBLE);
	}
	if (abilities.manaShield) {
		start(CONDITION_MANASHIELD);
	}
}

void PlayerConditions::startItemCare(ConditionId_t source, const Abilities &abilities) const {
	for (const auto type : abilities.conditionSuppressions) {
		m_player.m_conditionProtection.suppress(type);
	}
	m_player.sendIcons();

	if (abilities.regeneration) {
		const RegenerationValues values {
			.health = abilities.getHealthGain(),
			.healthInterval = abilities.getHealthTicks(),
			.mana = abilities.getManaGain(),
			.manaInterval = abilities.getManaTicks(),
		};
		m_player.addCondition(Condition::createRegeneration(source, values));
	}
}

void PlayerConditions::endItemStates(ConditionId_t source, const Abilities &abilities) const {
	if (abilities.invisible) {
		m_player.removeCondition(CONDITION_INVISIBLE, source);
	}
	if (abilities.manaShield) {
		m_player.removeCondition(CONDITION_MANASHIELD, source);
	}
	if (abilities.regeneration) {
		m_player.removeCondition(CONDITION_REGENERATION, source);
	}
}

void PlayerConditions::endItemCare(const Abilities &abilities) const {
	bool released = false;
	for (const auto type : abilities.conditionSuppressions) {
		m_player.m_conditionProtection.release(type);
		released |= type != CONDITION_NONE;
	}
	if (released) {
		m_player.sendIcons();
	}
}

void PlayerConditions::pacifyAfterStairs() const {
	if (const int32_t duration = g_configManager().getNumber(STAIRHOP_DELAY); duration > 0) {
		m_player.addCondition(Condition::create(CONDITION_PACIFIED, { .source = CONDITIONID_DEFAULT, .duration = duration }));
	}
}

namespace {
	// The spell or the group of a cooldown. Numbers that are too big are of none.
	uint16_t cooldownNumber(const Condition &cooldown) {
		const uint32_t number = cooldown.getSubId();
		return number <= std::numeric_limits<uint16_t>::max() ? static_cast<uint16_t>(number) : 0;
	}

	inline void setCooldown(const Player &player, Condition &cooldown, bool isGroup, uint16_t number, int32_t rest) {
		cooldown.setDuration(rest);
		if (isGroup) {
			player.sendSpellGroupCooldown(static_cast<SpellGroup_t>(number), rest);
		} else {
			player.sendSpellCooldown(number, rest);
		}
	}
}

void PlayerConditions::shortenByMomentum() const {
	constexpr int32_t gain = 2000;
	for (const auto &condition : m_player.conditions) {
		const bool isGroup = condition->getType() == CONDITION_SPELLGROUPCOOLDOWN;
		if (!isGroup && condition->getType() != CONDITION_SPELLCOOLDOWN) {
			continue;
		}
		const uint16_t number = cooldownNumber(*condition);
		if (!isGroup || number > SPELLGROUP_SUPPORT) {
			setCooldown(m_player, *condition, isGroup, number, std::max(0, condition->getDuration() - gain));
		}
	}
}

void PlayerConditions::shortenCooldowns(bool spenders, bool builders, int32_t milliseconds) const {
	const bool all = !spenders && !builders;
	for (const auto &condition : m_player.conditions) {
		const bool isGroup = condition->getType() == CONDITION_SPELLGROUPCOOLDOWN;
		if (!isGroup && condition->getType() != CONDITION_SPELLCOOLDOWN) {
			continue;
		}
		const uint16_t number = cooldownNumber(*condition);
		const auto &spell = g_spells().getInstantSpellById(number);
		if (!spell && !isGroup) {
			g_logger().error("[{}] - Player {} has a cooldown of an unknown spell: {}", __FUNCTION__, m_player.getName(), number);
			continue;
		}
		// The number of a group is also searched as a spell, and a group that is not found is always shortened.
		if (all || !spell || (spenders && spell->isSpender()) || (builders && spell->isBuilder())) {
			const int32_t rest = milliseconds > 0 ? std::max(0, condition->getDuration() - milliseconds) : 0;
			setCooldown(m_player, *condition, isGroup, number, rest);
		}
	}
}

std::unordered_set<PlayerIcon> PlayerConditions::icons(size_t maximum) const {
	std::unordered_set<PlayerIcon> shown;
	for (const auto &condition : m_player.conditions) {
		if (m_player.isSuppress(condition->getType(), false)) {
			continue;
		}
		const auto icons = condition->getIcons();
		for (size_t number = 0; number < icons.size(); ++number) {
			if (icons.test(number)) {
				shown.insert(static_cast<PlayerIcon>(number));
			}
		}
		// One condition can add two icons and pass the maximum, and then the search goes on.
		if (shown.size() == maximum) {
			break;
		}
	}
	return shown;
}

bool PlayerConditions::startYell() const {
	if (m_player.hasCondition(CONDITION_YELLTICKS)) {
		return false;
	}
	if (m_player.getAccountType() < AccountType::ACCOUNT_TYPE_GAMEMASTER) {
		constexpr int32_t wait = 30000;
		m_player.addCondition(Condition::create(CONDITION_YELLTICKS, { .source = CONDITIONID_DEFAULT, .duration = wait }));
	}
	return true;
}

void PlayerConditions::mute() const {
	uint32_t &nextOffense = Player::muteCountMap.try_emplace(m_player.getGUID(), 1).first->second;
	const uint32_t offense = nextOffense++;
	const uint32_t seconds = 5 * offense * offense;
	m_player.addCondition(Condition::create(CONDITION_MUTED, { .source = CONDITIONID_DEFAULT, .duration = static_cast<int32_t>(seconds * 1000) }));
	m_player.sendTextMessage(MESSAGE_FAILURE, fmt::format("You are muted for {} seconds.", seconds));
}

uint32_t PlayerConditions::mutedSeconds() const {
	if (m_player.hasFlag(PlayerFlags_t::CannotBeMuted)) {
		return 0;
	}
	return static_cast<uint32_t>(m_player.conditions.longestDuration(CONDITION_MUTED)) / 1000;
}
