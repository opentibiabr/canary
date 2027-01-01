/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "declarations.hpp"
#include "game/movement/position.hpp"
#include "lua/global/lua_variant.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <optional>
	#include <string>
	#include <string_view>
#endif

class Creature;
class InstantSpell;
class Item;
class Player;
class RuneSpell;
class Spell;

/// How a player used a rune.
struct RuneUse {
	const std::shared_ptr<Item> &item;
	const std::shared_ptr<Creature> &creature;
	const Position &toPosition;
	bool isHotkey = false;
};

/// One cast of a player: check, aim, run the script and pay. It lives only during the cast, and it owns the spell, because the
/// script can load all the spells again.
class SpellCast {
public:
	SpellCast(const std::shared_ptr<Player> &player, const std::shared_ptr<InstantSpell> &spell);
	SpellCast(const std::shared_ptr<Player> &player, const std::shared_ptr<RuneSpell> &spell);

	/// The parameter can become the real name of the player that it names.
	[[nodiscard]] bool castInstant(std::string &parameter, const Position* requestedPosition);
	[[nodiscard]] bool useRune(const RuneUse &use);

private:
	/// Why a cast stops, and what the player gets for it.
	struct Refusal {
		/// Nothing to send without a value.
		std::optional<ReturnValue> message {};
		bool puff = false;
		bool startsCooldowns = false;
		std::string_view failureText {};
	};

	struct Aim {
		LuaVariant variant;
		uint32_t originalTargetId = 0;
		/// The creature that decides the protection zone lock.
		std::shared_ptr<Creature> lockTarget;
		/// The player that the parameter named.
		std::shared_ptr<Player> namedPlayer;
	};

	/// Sends what the player gets. It is always false.
	bool refuse(const Refusal &refusal) const;

	[[nodiscard]] std::optional<Refusal> check() const;
	[[nodiscard]] std::optional<Refusal> checkState() const;
	[[nodiscard]] std::optional<Refusal> checkResources() const;
	[[nodiscard]] std::optional<Refusal> checkPermission() const;
	[[nodiscard]] std::optional<Refusal> checkStacked() const;

	[[nodiscard]] std::optional<Refusal> aimInstant(Aim &aim, std::string &parameter, const Position* requestedPosition) const;
	[[nodiscard]] std::optional<Refusal> aimAtPosition(Aim &aim, const Position &position) const;
	[[nodiscard]] std::optional<Refusal> aimAtCreature(Aim &aim, std::string &parameter) const;
	[[nodiscard]] std::optional<Refusal> aimAtText(Aim &aim, std::string &parameter) const;
	[[nodiscard]] std::optional<Refusal> aimAhead(Aim &aim) const;
	/// The position is always on the floor of the player.
	[[nodiscard]] std::optional<Refusal> checkInstantPosition(const Position &position) const;
	[[nodiscard]] std::optional<Refusal> checkRunePosition(const Position &position) const;
	[[nodiscard]] std::optional<Refusal> checkRuneTarget(const std::shared_ptr<Creature> &target) const;

	void lockProtectionZone(const std::shared_ptr<Creature> &target) const;
	/// Everything that a successful cast changes, in this order. The costs are the last ones.
	void pay() const;
	void spendHarmony() const;
	void payCosts(uint32_t mana, uint32_t soul) const;

	const std::shared_ptr<Player> m_player;
	const std::shared_ptr<Spell> m_spell;
	/// Only one of the two, which is the spell above.
	const InstantSpell* const m_instant = nullptr;
	const RuneSpell* const m_rune = nullptr;
};
