/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/weapons/weapon_formulas.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cmath>
#endif

namespace {
	/// The chance from one distance: the skill up to a limit, times a factor, plus a bonus.
	struct HitChanceRow {
		uint32_t usefulSkill = 0;
		float factor = 0.0f;
		int32_t bonus = 0;
	};

	/// The index is the distance. A shot from the same place, or from 8 tiles and more, has no chance of its own.
	using HitChanceTable = std::array<HitChanceRow, 8>;

	constexpr HitChanceTable thrownHitChances { {
		{},
		{ 74, 1.0f, 1 },
		{ 28, 2.40f, 8 },
		{ 45, 1.55f, 6 },
		{ 58, 1.25f, 3 },
		{ 74, 1.0f, 1 },
		{ 90, 0.80f, 3 },
		{ 104, 0.70f, 2 },
	} };

	constexpr HitChanceTable ammunitionHitChances { {
		{},
		{ 74, 1.20f, 1 },
		{ 28, 3.20f, 0 },
		{ 45, 2.0f, 0 },
		{ 58, 1.55f, 0 },
		{ 74, 1.20f, 1 },
		{ 90, 1.0f, 0 },
		{ 90, 1.0f, 0 },
	} };

	constexpr HitChanceTable accurateHitChances { {
		{},
		{ 73, 1.35f, 1 },
		{ 30, 3.20f, 4 },
		{ 48, 2.05f, 2 },
		{ 65, 1.50f, 2 },
		{ 73, 1.35f, 1 },
		{ 87, 1.20f, -4 },
		{ 90, 1.10f, 1 },
	} };

	int32_t readHitChance(const HitChanceTable &table, uint32_t distanceSkill, uint32_t distance) {
		if (distance >= table.size()) {
			return 0;
		}
		const auto &row = table[distance];
		return static_cast<int32_t>(static_cast<float>(std::min(distanceSkill, row.usefulSkill)) * row.factor) + row.bonus;
	}

	/// What the level alone gives.
	int32_t getLevelDamage(uint32_t level) {
		return static_cast<int32_t>(level / 5);
	}

	/// The distance formulas count in single precision and the melee ones in double precision. It changes the last point of some damages.
	float getRawDistanceDamage(const WeaponFormulas::AttackerPower &power, int32_t attack) {
		return std::round(0.09f * power.attackFactor * static_cast<float>(power.skill) * static_cast<float>(attack) + static_cast<float>(getLevelDamage(power.level)));
	}
}

namespace WeaponFormulas {
	int32_t getMaxMonsterMeleeDamage(int32_t skill, int32_t attack) {
		return static_cast<int32_t>(std::ceil(skill * (attack * 0.05) + attack * 0.5));
	}

	int32_t getMaxMeleeDamage(const AttackerPower &power, int32_t attack) {
		if (attack <= 0) {
			return 0;
		}
		return static_cast<int32_t>(std::round(0.085 * power.attackFactor * attack * power.skill + getLevelDamage(power.level)));
	}

	DamageLimits getMeleeLimits(const AttackerPower &power, int32_t itemAttack, int32_t elementAttack, double proficiencyAttack, float vocationFactor) {
		const int32_t physicalAttack = std::max(0, itemAttack);
		const auto attack = static_cast<int32_t>(physicalAttack + elementAttack + proficiencyAttack);
		return {
			.least = physicalAttack > 0 ? getLevelDamage(power.level) : 0,
			.most = static_cast<int32_t>(static_cast<float>(getMaxMeleeDamage(power, attack)) * vocationFactor),
		};
	}

	DamageLimits getMeleeElementLimits(const AttackerPower &power, int32_t elementAttack, float vocationFactor) {
		return {
			.least = getLevelDamage(power.level),
			.most = static_cast<int32_t>(static_cast<float>(getMaxMeleeDamage(power, elementAttack)) * vocationFactor),
		};
	}

	int32_t getMaxDistanceDamage(const AttackerPower &power, int32_t attack) {
		return static_cast<int32_t>(getRawDistanceDamage(power, attack));
	}

	DamageLimits getDistanceLimits(const AttackerPower &power, int32_t attack, bool hasElement, ShotTarget target, float vocationFactor) {
		DamageLimits limits { .least = getLevelDamage(power.level), .most = getMaxDistanceDamage(power, attack) };
		if (target == ShotTarget::Player) {
			limits.least /= hasElement ? 4 : 2;
		} else if (hasElement) {
			limits.least /= 2;
			limits.most /= 2;
		}
		// Only the whole part of the factor counts here, so a factor below 1 is zero.
		limits.most *= static_cast<int32_t>(vocationFactor);
		return limits;
	}

	DamageLimits getDistanceElementLimits(const AttackerPower &power, int32_t attack, ShotTarget target, float vocationFactor) {
		DamageLimits limits { .least = getLevelDamage(power.level), .most = static_cast<int32_t>(getRawDistanceDamage(power, attack) / 2) };
		if (target == ShotTarget::Player) {
			limits.least /= 4;
		} else if (target == ShotTarget::Other) {
			limits.least /= 2;
		}
		limits.most = static_cast<int32_t>(static_cast<float>(limits.most) * vocationFactor);
		return limits;
	}

	int32_t getHitChance(uint32_t distanceSkill, uint32_t distance, int32_t maxHitChance) {
		switch (maxHitChance) {
			case 75:
				return readHitChance(thrownHitChances, distanceSkill, distance);
			case 90:
				return readHitChance(ammunitionHitChances, distanceSkill, distance);
			case 100:
				return readHitChance(accurateHitChances, distanceSkill, distance);
			default:
				return maxHitChance;
		}
	}

	DamageShares splitDamage(int32_t total, int32_t attack, int32_t elementAttack) {
		if (elementAttack <= 0) {
			return { .physical = total, .element = 0 };
		}
		// The division is first. The other order rounds some damages to another point.
		const auto wholeAttack = static_cast<float>(attack + elementAttack);
		return {
			.physical = static_cast<int32_t>(static_cast<float>(total) * (static_cast<float>(attack) / wholeAttack)),
			.element = static_cast<int32_t>(static_cast<float>(total) * (static_cast<float>(elementAttack) / wholeAttack)),
		};
	}
}
