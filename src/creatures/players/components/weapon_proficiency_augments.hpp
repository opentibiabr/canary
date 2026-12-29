/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cmath>
	#include <cstdint>
	#include <limits>
#endif

#include "enums/weapon_proficiency.hpp"

namespace WeaponProficiencyAugments {
	constexpr int32_t MODIFIER_SCALE = 10'000;
	constexpr int32_t PERCENTAGE_POINT_SCALE = 100;
	constexpr int32_t MILLISECONDS_PER_SECOND = 1'000;

	enum class Type : uint8_t {
		DAMAGE = 2,
		HEAL = 3,
		COOLDOWN = 6,
		LIFE_LEECH = 14,
		MANA_LEECH = 15,
		CRITICAL_DAMAGE = 16,
		CRITICAL_CHANCE = 17,
	};

	[[nodiscard]] inline bool isSupported(uint8_t augmentType) {
		switch (static_cast<Type>(augmentType)) {
			case Type::DAMAGE:
			case Type::HEAL:
			case Type::COOLDOWN:
			case Type::LIFE_LEECH:
			case Type::MANA_LEECH:
			case Type::CRITICAL_DAMAGE:
			case Type::CRITICAL_CHANCE:
				return true;
			default:
				return false;
		}
	}

	[[nodiscard]] inline bool isValidPerkValue(WeaponProficiencyBonus_t perkType, uint8_t augmentType, double value) {
		if (!std::isfinite(value)) {
			return false;
		}

		if (perkType == WeaponProficiencyBonus_t::SPELL_AUGMENT && static_cast<Type>(augmentType) == Type::COOLDOWN) {
			return value <= 0.0;
		}
		return value >= 0.0;
	}

	[[nodiscard]] inline bool isValidCatalogPerk(WeaponProficiencyBonus_t perkType, uint8_t augmentType, uint16_t spellId, double value) {
		if (!isValidPerkValue(perkType, augmentType, value)) {
			return false;
		}

		return perkType != WeaponProficiencyBonus_t::SPELL_AUGMENT
			|| (isSupported(augmentType) && spellId != 0);
	}

	[[nodiscard]] inline int32_t scaleFractionToModifier(double value) {
		if (!std::isfinite(value) || value <= 0.0) {
			return 0;
		}

		const double scaled = value * MODIFIER_SCALE;
		if (scaled >= std::numeric_limits<int32_t>::max()) {
			return std::numeric_limits<int32_t>::max();
		}
		return static_cast<int32_t>(std::lround(scaled));
	}

	[[nodiscard]] inline int32_t scaleFractionToPercentagePoints(double value) {
		if (!std::isfinite(value) || value <= 0.0) {
			return 0;
		}

		const double scaled = value * PERCENTAGE_POINT_SCALE;
		if (scaled >= std::numeric_limits<int32_t>::max()) {
			return std::numeric_limits<int32_t>::max();
		}
		return static_cast<int32_t>(std::lround(scaled));
	}

	[[nodiscard]] inline int32_t cooldownSecondsToMilliseconds(double value) {
		if (!std::isfinite(value) || value >= 0.0) {
			return 0;
		}

		const double milliseconds = std::abs(value) * MILLISECONDS_PER_SECOND;
		if (milliseconds >= std::numeric_limits<int32_t>::max()) {
			return std::numeric_limits<int32_t>::max();
		}
		return static_cast<int32_t>(std::lround(milliseconds));
	}
}
