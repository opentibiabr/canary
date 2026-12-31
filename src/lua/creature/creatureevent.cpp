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
	#include <cmath>
	#include <limits>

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

	/// The amount without its sign. It is a double, because the lowest int32_t has no positive value.
	[[nodiscard]] double getSize(int32_t amount) {
		return std::fabs(static_cast<double>(amount));
	}

	/// The size of an amount that a script returned, up to the largest int32_t. What is not a number is 0.
	[[nodiscard]] int32_t readSize(lua_State* L, int position) {
		constexpr auto largest = std::numeric_limits<int32_t>::max();
		const double size = std::fabs(lua_tonumber(L, position));
		if (std::isnan(size)) {
			return 0;
		}
		return size < largest ? static_cast<int32_t>(size) : largest;
	}

	/// The four values that a script of health returns are numbers, and the two amounts are not negative.
	[[nodiscard]] bool isHealthChangeReturn(lua_State* L) {
		const auto isAmountAndType = [L](int position) {
			return Lua::isNumber(L, position) && lua_tonumber(L, position) >= 0 && Lua::isNumber(L, position + 1);
		};
		return isAmountAndType(-4) && isAmountAndType(-2);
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
	m_warnedHealthChangeReturn = false;
}

void CreatureEvent::takeFunctionOf(const CreatureEvent &other) {
	m_function = other.m_function;
	m_loaded = other.m_loaded;
}

bool CreatureEvent::executeOnLogin(const std::shared_ptr<Player> &player) const {
	// onLogin receives player
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeOnLogin - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player);
}

bool CreatureEvent::executeOnLogout(const std::shared_ptr<Player> &player) const {
	// onLogout receives player
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeOnLogout - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player);
}

bool CreatureEvent::executeOnThink(const std::shared_ptr<Creature> &creature, uint32_t interval) const {
	// onThink receives creature, interval
	const auto describe = [this, &creature] {
		return fmt::format("[CreatureEvent::executeOnThink - Creature {} event {}] ", creature->getName(), m_name);
	};
	return m_function.callForAnswer(describe, creature, interval);
}

bool CreatureEvent::executeOnPrepareDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &killer, int realDamage) const {
	// onPrepareDeath receives creature, killer, realDamage
	const auto describe = [this, &creature, &killer] {
		return fmt::format("[CreatureEvent::executeOnPrepareDeath - Creature {} killer {} event {}] ", creature->getName(), getNameOrNil(killer), m_name);
	};
	return m_function.callForAnswer(describe, creature, killer, realDamage);
}

bool CreatureEvent::executeOnDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &corpse, const std::shared_ptr<Creature> &killer, const std::shared_ptr<Creature> &mostDamageKiller, bool lastHitUnjustified, bool mostDamageUnjustified) const {
	// onDeath receives creature, corpse, lastHitKiller, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified
	const auto describe = [this, &creature, &killer] {
		return fmt::format("[CreatureEvent::executeOnDeath - Creature {} killer {} event {}] ", creature->getName(), getNameOrNil(killer), m_name);
	};
	return m_function.callForAnswer(describe, creature, corpse, killer, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified);
}

void CreatureEvent::executeOnKill(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target, bool lastHit) const {
	// onKill receives creature, target, lastHit
	const auto describe = [this, &creature, &target] {
		return fmt::format("[CreatureEvent::executeOnKill - Creature {} target {} event {}] ", creature->getName(), target->getName(), m_name);
	};
	g_logger().warn("{}Deprecated use of onKill event. Use registered onDeath events instead for better performance.", describe());
	m_function.call(describe, creature, target, lastHit);
}

bool CreatureEvent::executeAdvance(const std::shared_ptr<Player> &player, skills_t skill, uint32_t oldLevel, uint32_t newLevel) const {
	// onAdvance receives player, skill, oldLevel, newLevel
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeAdvance - Player {} event {}] ", player->getName(), m_name);
	};
	// The scripts receive the number of the skill without a sign.
	return m_function.callForAnswer(describe, player, static_cast<uint32_t>(skill), oldLevel, newLevel);
}

void CreatureEvent::executeModalWindow(const std::shared_ptr<Player> &player, uint32_t modalWindowId, uint8_t buttonId, uint8_t choiceId) const {
	// onModalWindow receives player, modalWindowId, buttonId, choiceId
	const auto describe = [this, &player, modalWindowId] {
		return fmt::format("[CreatureEvent::executeModalWindow - Player {} modal window id {} event {}] ", player->getName(), modalWindowId, m_name);
	};
	m_function.call(describe, player, modalWindowId, buttonId, choiceId);
}

bool CreatureEvent::executeTextEdit(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::string &text) const {
	// onTextEdit receives player, item, text
	const auto describe = [this, &player] {
		return fmt::format("[CreatureEvent::executeTextEdit - Player {} event {}] ", player->getName(), m_name);
	};
	return m_function.callForAnswer(describe, player, item, text);
}

void CreatureEvent::executeHealthChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage) {
	// onHealthChange receives creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin
	const auto describe = [this, &creature, &attacker] {
		return fmt::format("[CreatureEvent::executeHealthChange - Creature {} attacker {} event {}] ", creature->getName(), getNameOrNil(attacker), m_name);
	};
	const auto readHealth = [this, &damage](lua_State* L) {
		if (!m_warnedHealthChangeReturn && !isHealthChangeReturn(L)) {
			m_warnedHealthChangeReturn = true;
			g_logger().warn("[CreatureEvent::executeHealthChange - Event {}] "
			                "Wrong return of onHealthChange in {}. Return primaryDamage, primaryType, secondaryDamage, secondaryType. "
			                "The amounts are never negative, the type tells damage from healing. "
			                "To block the change, return 0, primaryType, 0, secondaryType. "
			                "This event does not warn again until the scripts are reloaded.",
			                m_name, m_function.getFile());
		}

		damage.primary.type = Lua::getNumber<CombatType_t>(L, -3);
		damage.secondary.type = Lua::getNumber<CombatType_t>(L, -1);
		// The engine keeps a damage as a negative number, and the primary type decides the sign of both values.
		const int32_t sign = damage.primary.type == COMBAT_HEALING ? 1 : -1;
		damage.primary.value = sign * readSize(L, -4);
		damage.secondary.value = sign * readSize(L, -2);
	};
	// The scripts receive the sizes, and the type tells damage from healing.
	m_function.callForResults<4>(describe, readHealth, creature, attacker, getSize(damage.primary.value), damage.primary.type, getSize(damage.secondary.value), damage.secondary.type, damage.origin);
}

void CreatureEvent::executeManaChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage) const {
	// onManaChange receives creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin
	const auto describe = [this, &creature, &attacker] {
		return fmt::format("[CreatureEvent::executeManaChange - Creature {} attacker {} event {}] ", creature->getName(), getNameOrNil(attacker), m_name);
	};
	const auto readMana = [&damage](lua_State* L) {
		damage.primary.value = Lua::getNumber<int32_t>(L, -4);
		damage.primary.type = Lua::getNumber<CombatType_t>(L, -3);
		damage.secondary.value = Lua::getNumber<int32_t>(L, -2);
		damage.secondary.type = Lua::getNumber<CombatType_t>(L, -1);
	};
	m_function.callForResults<4>(describe, readMana, creature, attacker, damage);
}

void CreatureEvent::executeExtendedOpcode(const std::shared_ptr<Player> &player, uint8_t opcode, const std::string &buffer) const {
	// onExtendedOpcode receives player, opcode, buffer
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

bool CreatureEvents::playerLogout(const std::shared_ptr<Player> &player, std::string* refusedBy) const {
	return runUntilRefused(CREATURE_EVENT_LOGOUT, [&player, refusedBy](const CreatureEvent &event) {
		const bool isAllowed = event.executeOnLogout(player);
		if (!isAllowed && refusedBy) {
			*refusedBy = event.getName();
		}
		return isAllowed;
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
