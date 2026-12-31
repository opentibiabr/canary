/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "lua/lua_definitions.hpp"
#include "lua/scripts/script_function.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <functional>
	#include <map>
	#include <memory>
	#include <string>
	#include <string_view>
#endif

class Creature;
class Item;
class Player;

struct CombatDamage;

enum skills_t : int8_t;

/// One kind of creature event.
struct CreatureEventKind {
	CreatureEventType_t type;
	std::string_view word; ///< For the method type() of the scripts, in lower case.
	std::string_view callbackName; ///< The method that receives the function. The tests compare it with the methods for Lua.
};

inline constexpr std::array creatureEventKinds {
	CreatureEventKind { CREATURE_EVENT_LOGIN, "login", "onLogin" },
	CreatureEventKind { CREATURE_EVENT_LOGOUT, "logout", "onLogout" },
	CreatureEventKind { CREATURE_EVENT_THINK, "think", "onThink" },
	CreatureEventKind { CREATURE_EVENT_PREPAREDEATH, "preparedeath", "onPrepareDeath" },
	CreatureEventKind { CREATURE_EVENT_DEATH, "death", "onDeath" },
	CreatureEventKind { CREATURE_EVENT_KILL, "kill", "onKill" },
	CreatureEventKind { CREATURE_EVENT_ADVANCE, "advance", "onAdvance" },
	CreatureEventKind { CREATURE_EVENT_MODALWINDOW, "modalwindow", "onModalWindow" },
	CreatureEventKind { CREATURE_EVENT_TEXTEDIT, "textedit", "onTextEdit" },
	CreatureEventKind { CREATURE_EVENT_HEALTHCHANGE, "healthchange", "onHealthChange" },
	CreatureEventKind { CREATURE_EVENT_MANACHANGE, "manachange", "onManaChange" },
	CreatureEventKind { CREATURE_EVENT_EXTENDED_OPCODE, "extendedopcode", "onExtendedOpcode" },
};

/// The kind that a script names, in upper or lower case. An unknown word is CREATURE_EVENT_NONE.
[[nodiscard]] CreatureEventType_t getCreatureEventType(std::string_view word);

/**
 * One event that a script registers with a name. Each function that starts with "execute" runs one kind, and what the script returns
 * is explained in docs/systems/script-events.md.
 */
class CreatureEvent final {
public:
	CreatureEvent() = default;

	[[nodiscard]] CreatureEventType_t getEventType() const {
		return m_type;
	}
	[[nodiscard]] const std::string &getName() const {
		return m_name;
	}
	/// Only before the registration, because the name is the key of the event.
	void setName(const std::string &name) {
		m_name = name;
	}

	/// An event that is not loaded never runs. A reload leaves this way the events that their scripts do not register again.
	[[nodiscard]] bool isLoaded() const {
		return m_loaded;
	}
	void setLoaded(bool loaded) {
		m_loaded = loaded;
	}

	/// Takes the function on the top of the Lua stack.
	bool bindFunction();
	[[nodiscard]] bool hasFunction() const {
		return m_function.isBound();
	}

	bool executeOnLogin(const std::shared_ptr<Player> &player) const;
	bool executeOnLogout(const std::shared_ptr<Player> &player) const;
	bool executeOnThink(const std::shared_ptr<Creature> &creature, uint32_t interval) const;
	bool executeOnPrepareDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &killer, int realDamage) const;
	bool executeOnDeath(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &corpse, const std::shared_ptr<Creature> &killer, const std::shared_ptr<Creature> &mostDamageKiller, bool lastHitUnjustified, bool mostDamageUnjustified) const;
	/**
	 * @deprecated The onDeath events of the creature that dies replace it. Each run writes a warning.
	 */
	void executeOnKill(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target, bool lastHit) const;
	bool executeAdvance(const std::shared_ptr<Player> &player, skills_t skill, uint32_t oldLevel, uint32_t newLevel) const;
	void executeModalWindow(const std::shared_ptr<Player> &player, uint32_t modalWindowId, uint8_t buttonId, uint8_t choiceId) const;
	bool executeTextEdit(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::string &text) const;
	/// The first wrong return of the script after each load writes a warning.
	void executeHealthChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage);
	void executeManaChange(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &attacker, CombatDamage &damage) const;
	void executeExtendedOpcode(const std::shared_ptr<Player> &player, uint8_t opcode, const std::string &buffer) const;

private:
	/// The registry keeps its events separated by kind, so only it changes the kind and the function of an event.
	friend class CreatureEvents;

	/// Forgets the function. The name and the kind stay, because the creatures that have this event keep the same object.
	void unload();
	/// Takes only the function of the other event, and if it is loaded.
	void takeFunctionOf(const CreatureEvent &other);

	std::string m_name;
	ScriptFunction m_function;
	CreatureEventType_t m_type = CREATURE_EVENT_NONE;
	bool m_loaded = false;
	bool m_warnedHealthChangeReturn = false;
};

/**
 * All the creature events of the server.
 *
 * An event is never removed, not even by a reload: the creatures keep the object, and the scripts give it a new function. The events
 * of login, logout and advance run for every player. The other kinds run only for the creatures that have the event.
 */
class CreatureEvents final {
public:
	CreatureEvents() = default;

	// non-copyable
	CreatureEvents(const CreatureEvents &) = delete;
	CreatureEvents &operator=(const CreatureEvents &) = delete;

	static CreatureEvents &getInstance();

	/// These three stop at the first event that refuses, and then return false. The logout can tell the name of that event.
	bool playerLogin(const std::shared_ptr<Player> &player) const;
	bool playerLogout(const std::shared_ptr<Player> &player, std::string* refusedBy = nullptr) const;
	bool playerAdvance(const std::shared_ptr<Player> &player, skills_t skill, uint32_t oldLevel, uint32_t newLevel) const;

	/// It finds only an event that is loaded.
	[[nodiscard]] std::shared_ptr<CreatureEvent> getEventByName(const std::string &name) const;

	/// Returns true only for a new name. After a reload, the event of before takes the function of this one and the answer is false.
	bool registerLuaEvent(const std::shared_ptr<CreatureEvent> &event);
	/// The only way to set the kind of an event, because the scripts can change it also after the registration.
	void changeEventType(const std::shared_ptr<CreatureEvent> &event, CreatureEventType_t type);
	/// Takes the function of all the events. They stay registered and wait for the scripts to register them again.
	void clear();

private:
	using EventMap = std::map<std::string, std::shared_ptr<CreatureEvent>, std::less<>>;

	template <typename Execute>
	[[nodiscard]] bool runUntilRefused(CreatureEventType_t type, const Execute &execute) const;

	EventMap m_events;
	/// The same events separated by kind, so that a login visits only the login events. The position is the number of the kind.
	std::array<EventMap, creatureEventKinds.size() + 1> m_eventsByKind;
};

constexpr auto g_creatureEvents = CreatureEvents::getInstance;
