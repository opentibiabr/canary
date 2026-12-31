/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creatureevent.hpp"

#include "creatures/players/player.hpp"
#include "items/item.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/scripts.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cstdlib>

	#include <fmt/format.h>
#endif

namespace {
	// The registry uses the number of the kind as a position.
	consteval bool hasOneRowPerCreatureEventKind() {
		for (size_t i = 0; i < creatureEventKinds.size(); ++i) {
			if (creatureEventKinds[i].type != i + 1) {
				return false;
			}
		}
		return creatureEventKinds.back().type == CREATURE_EVENT_EXTENDED_OPCODE;
	}
	static_assert(hasOneRowPerCreatureEventKind(), "each kind of creature event needs its row, in the order of the enum");

	/// A field or a condition can hurt a creature with nobody behind it.
	[[nodiscard]] std::string getNameOrNil(const std::shared_ptr<Creature> &creature) {
		return creature ? creature->getName() : "nil";
	}

	/// Reads a value and, in the position after it, its type. What is not a number is 0.
	void readDamagePart(lua_State* L, int position, int32_t &value, CombatType_t &type) {
		value = Lua::getNumber<int32_t>(L, position);
		type = Lua::getNumber<CombatType_t>(L, position + 1);
	}

	/// Reads the four values that the scripts of health and mana return.
	void readDamage(lua_State* L, CombatDamage &damage) {
		readDamagePart(L, -4, damage.primary.value, damage.primary.type);
		readDamagePart(L, -2, damage.secondary.value, damage.secondary.type);
	}
}

CreatureEventType_t getCreatureEventType(std::string_view word) {
	const auto kind = std::ranges::find(creatureEventKinds, asLowerCaseString(std::string(word)), &CreatureEventKind::word);
	return kind != creatureEventKinds.end() ? kind->type : CREATURE_EVENT_NONE;
}

bool CreatureEvent::bindFunction() {
	return m_function.bindFromStack("CreatureEvent");
}

void CreatureEvent::unload() {
	m_function.reset();
	m_loaded = false;
}

void CreatureEvent::takeFunctionOf(const CreatureEvent &other) {
	m_function = other.m_function;
	m_loaded = other.m_loaded;
}

bool CreatureEvent::executeOnLogin(const std::shared_ptr<Player> &player) const {
	// onLogin(player)
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeOnLogin - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player);
}

bool CreatureEvent::executeOnLogout(const std::shared_ptr<Player> &player) const {
	// onLogout(player)
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeOnLogout - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player);
}

bool CreatureEvent::executeOnThink(const std::shared_ptr<Creature> &creature, uint32_t interval) const {
	// onThink(creature, interval)
	const auto describe = [this, &creature] {
		return fmt::format("[CreatureEvent::executeOnThink - Creature {} event {}] ", creature->getName(), m_name);
	};
	return m_function.callForAnswer(describe, creature, interval);
}

bool CreatureEvent::executeOnPrepareDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &killer, int realDamage) const {
	// onPrepareDeath(creature, killer, realDamage)
	const auto describe = [this, &creature, &killer] {
		return fmt::format("[CreatureEvent::executeOnPrepareDeath - Creature {} killer {} event {}] ", creature->getName(), getNameOrNil(killer), m_name);
	};
	return m_function.callForAnswer(describe, creature, killer, realDamage);
}

bool CreatureEvent::executeOnDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &corpse, const std::shared_ptr<Creature> &killer, const std::shared_ptr<Creature> &mostDamageKiller, bool lastHitUnjustified, bool mostDamageUnjustified) const {
	// onDeath(creature, corpse, lastHitKiller, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified)
	const auto describe = [this, &creature, &killer] {
		return fmt::format("[CreatureEvent::executeOnDeath - Creature {} killer {} event {}] ", creature->getName(), getNameOrNil(killer), m_name);
	};
	return m_function.callForAnswer(describe, creature, corpse, killer, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified);
}

void CreatureEvent::executeOnKill(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target, bool lastHit) const {
	// onKill(creature, target, lastHit)
	const auto describe = [this, &creature, &target] {
		return fmt::format("[CreatureEvent::executeOnKill - Creature {} target {} event {}] ", creature->getName(), target->getName(), m_name);
	};
	g_logger().warn("{}Deprecated use of onKill event. Use registered onDeath events instead for better performance.", describe());
	m_function.call(describe, creature, target, lastHit);
}

bool CreatureEvent::executeAdvance(const std::shared_ptr<Player> &player, skills_t skill, uint32_t oldLevel, uint32_t newLevel) const {
	// onAdvance(player, skill, oldLevel, newLevel)
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeAdvance - Player {} event {}] ", player->getName(), m_name);
	};
	// The scripts receive the number of the skill without a sign.
	return m_function.callForAnswer(describe, player, static_cast<uint32_t>(skill), oldLevel, newLevel);
}

void CreatureEvent::executeModalWindow(const std::shared_ptr<Player> &player, uint32_t modalWindowId, uint8_t buttonId, uint8_t choiceId) const {
	// onModalWindow(player, modalWindowId, buttonId, choiceId)
	const auto describe = [this, &player, modalWindowId] {
		return fmt::format("[CreatureEvent::executeModalWindow - Player {} modal window id {} event {}] ", player->getName(), modalWindowId, m_name);
	};
	m_function.call(describe, player, modalWindowId, buttonId, choiceId);
}

bool CreatureEvent::executeTextEdit(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::string &text) const {
	// onTextEdit(player, item, text)
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeTextEdit - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player, item, text);
}

void CreatureEvent::executeHealthChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage) const {
	// onHealthChange(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
	const auto describe = [this, &creature, &attacker] {
		return fmt::format("[CreatureEvent::executeHealthChange - Creature {} attacker {} event {}] ", creature->getName(), getNameOrNil(attacker), m_name);
	};
	const auto readHealth = [&damage](lua_State* L) {
		readDamage(L, damage);
		// The primary type decides the sign of both values, whatever the script returned: only a healing is positive.
		const int32_t sign = damage.primary.type == COMBAT_HEALING ? 1 : -1;
		damage.primary.value = sign * std::abs(damage.primary.value);
		damage.secondary.value = sign * std::abs(damage.secondary.value);
	};
	m_function.callForResults<4>(describe, readHealth, creature, attacker, damage);
}

void CreatureEvent::executeManaChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage) const {
	// onManaChange(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
	const auto describe = [this, &creature, &attacker] {
		return fmt::format("[CreatureEvent::executeManaChange - Creature {} attacker {} event {}] ", creature->getName(), getNameOrNil(attacker), m_name);
	};
	const auto readMana = [&damage](lua_State* L) {
		readDamage(L, damage);
	};
	m_function.callForResults<4>(describe, readMana, creature, attacker, damage);
}

void CreatureEvent::executeExtendedOpcode(const std::shared_ptr<Player> &player, uint8_t opcode, const std::string &buffer) const {
	// onExtendedOpcode(player, opcode, buffer)
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeExtendedOpcode - Player {} event {}] ", player->getName(), m_name);
	};
	m_function.call(describe, player, opcode, buffer);
}

CreatureEvents &CreatureEvents::getInstance() {
	return inject<CreatureEvents>();
}

template <typename Execute>
bool CreatureEvents::runUntilRefused(CreatureEventType_t type, const Execute &execute) const {
	const auto &events = m_eventsByKind[type];
	auto it = events.begin();
	while (it != events.end()) {
		// The script can register events, or give another kind to this one. So the next event is searched by name after the call.
		const auto event = it->second;
		if (event->isLoaded() && !execute(*event)) {
			return false;
		}
		it = events.upper_bound(event->getName());
	}
	return true;
}

bool CreatureEvents::playerLogin(const std::shared_ptr<Player> &player) const {
	return runUntilRefused(CREATURE_EVENT_LOGIN, [&player](const CreatureEvent &event) {
		return event.executeOnLogin(player);
	});
}

bool CreatureEvents::playerLogout(const std::shared_ptr<Player> &player) const {
	return runUntilRefused(CREATURE_EVENT_LOGOUT, [&player](const CreatureEvent &event) {
		return event.executeOnLogout(player);
	});
}

bool CreatureEvents::playerAdvance(const std::shared_ptr<Player> &player, skills_t skill, uint32_t oldLevel, uint32_t newLevel) const {
	return runUntilRefused(CREATURE_EVENT_ADVANCE, [&player, skill, oldLevel, newLevel](const CreatureEvent &event) {
		return event.executeAdvance(player, skill, oldLevel, newLevel);
	});
}

std::shared_ptr<CreatureEvent> CreatureEvents::getEventByName(const std::string &name) const {
	const auto it = m_events.find(name);
	return it != m_events.end() && it->second->isLoaded() ? it->second : nullptr;
}

bool CreatureEvents::registerLuaEvent(const std::shared_ptr<CreatureEvent> &event) {
	const auto type = event->getEventType();
	if (type == CREATURE_EVENT_NONE) {
		g_logger().error("[{}] - Trying to register event without type for script: {}", __FUNCTION__, g_scripts().getScriptInterface().getLoadingScriptName());
		return false;
	}

	const auto [it, isNew] = m_events.try_emplace(event->getName(), event);
	if (isNew) {
		m_eventsByKind[type].try_emplace(event->getName(), event);
		return true;
	}

	// After a reload the creatures still have the event of before, so it is the one that receives the new function.
	const auto &known = it->second;
	if (!known->isLoaded() && known->getEventType() == type) {
		known->takeFunctionOf(*event);
	}
	return false;
}

void CreatureEvents::changeEventType(const std::shared_ptr<CreatureEvent> &event, CreatureEventType_t type) {
	const auto &name = event->getName();
	const auto it = m_events.find(name);
	if (it != m_events.end() && it->second == event) {
		m_eventsByKind[event->getEventType()].erase(name);
		m_eventsByKind[type].try_emplace(name, event);
	}
	event->m_type = type;
}

void CreatureEvents::clear() {
	for (const auto &[name, event] : m_events) {
		event->unload();
	}
}
