/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
#endif

class Creature;
class Item;
class Player;
class Tile;
class Weapon;

struct CombatDamage;

/// One attack of a player with a weapon: a check, then a hit or a miss, and each one pays the costs at its end.
///
/// It lives only inside the call that attacks, so it keeps references to the objects of the caller. A script or a hit can change the
/// player, so the costs are always read again when they are paid.
class WeaponAttack {
public:
	WeaponAttack(const Weapon &weapon, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target);

	/// False when the player cannot attack from here or cannot pay, and then the attack must not go on.
	[[nodiscard]] bool check();
	/// The same for a shot. With ammunition the bow gives the range, and its own requirements count too.
	[[nodiscard]] bool checkWithBow();

	/// If the shot reaches the target. It always takes one random number, also for a shot that cannot miss.
	[[nodiscard]] bool drawHit() const;

	void hit() const;
	/// Hits the creatures at both sides of the target with a part of the damage, when the player has a bonus for it.
	void cleave() const;
	/// The shot lands on a random tile near the target. From beside the target it lands under it.
	void miss() const;

private:
	[[nodiscard]] int32_t getHitChance() const;
	[[nodiscard]] bool hasPerfectShot() const;
	[[nodiscard]] std::shared_ptr<Tile> drawLandingTile() const;

	/// The percent of the cleave is zero for the target of the attack.
	void strike(const std::shared_ptr<Creature> &creature, int32_t cleavePercent) const;
	void strikeCreaturesOn(const std::shared_ptr<Tile> &tile, int32_t cleavePercent) const;
	[[nodiscard]] CombatDamage drawDamage(const std::shared_ptr<Creature> &creature, int32_t cleavePercent) const;
	void sendAttackSound() const;

	void pay(const std::shared_ptr<Tile> &landingTile) const;
	void advanceSkill() const;
	void payPlayerCosts() const;
	void useUpItem(const std::shared_ptr<Tile> &landingTile) const;
	void removeOne() const;

	const Weapon &m_weapon;
	const std::shared_ptr<Player> &m_player;
	const std::shared_ptr<Item> &m_item;
	const std::shared_ptr<Creature> &m_target;
	/// Only for a shot of ammunition.
	std::shared_ptr<Item> m_bow;
	int32_t m_damagePercent = 0;
};
