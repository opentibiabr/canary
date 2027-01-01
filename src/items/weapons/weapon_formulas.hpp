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
#endif

/// The numbers of an attack with a weapon. Nothing here looks at the game or draws a random number, and the damages are positive.
namespace WeaponFormulas {
	/// The attacker decides these. The factor comes from the fight mode.
	struct AttackerPower {
		uint32_t level = 1;
		int32_t skill = 0;
		float attackFactor = 1.0f;
	};

	/// The least can be above the most: the draw between them does not need an order.
	struct DamageLimits {
		int32_t least = 0;
		int32_t most = 0;
	};

	struct DamageShares {
		int32_t physical = 0;
		int32_t element = 0;
	};

	/// Who receives the shot. A shot at nobody is what a spell asks for before it knows the target.
	enum class ShotTarget : uint8_t {
		Nobody,
		Player,
		Other,
	};

	[[nodiscard]] int32_t getMaxMonsterMeleeDamage(int32_t skill, int32_t attack);

	[[nodiscard]] int32_t getMaxMeleeDamage(const AttackerPower &power, int32_t attack);
	/// The proficiency adds to the attack before its decimals are cut.
	[[nodiscard]] DamageLimits getMeleeLimits(const AttackerPower &power, int32_t itemAttack, int32_t elementAttack, double proficiencyAttack, float vocationFactor);
	[[nodiscard]] DamageLimits getMeleeElementLimits(const AttackerPower &power, int32_t elementAttack, float vocationFactor);

	[[nodiscard]] int32_t getMaxDistanceDamage(const AttackerPower &power, int32_t attack);
	/// The part of the damage that is not of the element. With an element it is smaller.
	[[nodiscard]] DamageLimits getDistanceLimits(const AttackerPower &power, int32_t attack, bool hasElement, ShotTarget target, float vocationFactor);
	[[nodiscard]] DamageLimits getDistanceElementLimits(const AttackerPower &power, int32_t attack, ShotTarget target, float vocationFactor);

	/// The chance, in percent, of a shot from this many tiles. The most accurate ammunition can go below zero.
	/// A maximum of 75, 90 or 100 has its own row for each distance, and any other maximum is the chance itself.
	[[nodiscard]] int32_t getHitChance(uint32_t distanceSkill, uint32_t distance, int32_t maxHitChance);

	/// Each share is cut alone, so together they can be one or two points less than the total.
	[[nodiscard]] DamageShares splitDamage(int32_t total, int32_t attack, int32_t elementAttack);
}
