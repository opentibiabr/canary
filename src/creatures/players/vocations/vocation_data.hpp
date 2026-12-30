/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <string>
#endif

inline constexpr size_t vocationSkillCount = static_cast<size_t>(SKILL_LAST) + 1;

// One for each value of WheelGemQuality_t.
inline constexpr size_t vocationGemCount = 3;

// What multiplies the damage, the defense and the mitigation of a player. 1.0 changes nothing.
struct VocationFactors {
	float meleeDamage = 1.0f;
	float distanceDamage = 1.0f;
	float defense = 1.0f;
	float armor = 1.0f;

	float mitigation = 1.0f;
	float primaryShield = 1.0f;
	float secondaryShield = 1.0f;

	float pvpDamageReceived = 1.0f;
	float pvpDamageDealt = 1.0f;
};

// It gives an amount each time that the ticks, in milliseconds, pass. The soul is always one point.
struct VocationRegeneration {
	uint32_t healthTicks = 6;
	uint32_t healthAmount = 1;
	uint32_t manaTicks = 6;
	uint32_t manaAmount = 1;
	uint32_t soulTicks = 120000;
};

// What vocations.xml says about one vocation. An attribute that is not in the file keeps the value of here.
struct VocationData {
	std::string name = "none";
	std::string description {};
	// The number of the vocation in the client.
	uint8_t clientId = 0;
	// The vocation before any promotion. The wheel and the shared experience use it.
	uint8_t baseId = 0;
	// The vocation that is promoted to this one, or its own id when it is not a promotion.
	uint32_t fromVocation = 0;
	uint16_t avatarLookType = 0;
	bool hasMagicShield = false;
	bool canCombat = true;

	// For each level. The capacity is in the unit that the player sees, and the server counts it in hundredths of that.
	uint32_t capacityGain = 5;
	uint32_t healthGain = 5;
	uint32_t manaGain = 5;

	VocationRegeneration regeneration {};
	uint8_t soulMax = 100;

	// In milliseconds.
	uint32_t attackSpeed = 1500;
	uint32_t baseSpeed = 110;

	// How much more each level costs than the one before it. The skills are in the order of skills_t, and the last six, the
	// critical hit and the leeches, are not trained.
	float manaMultiplier = 4.0f;
	std::array<float, vocationSkillCount> skillMultipliers { 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 1.5f, 1.1f };

	VocationFactors factors {};
	// The names of the items, by quality.
	std::array<std::string, vocationGemCount> gemNames {};
};
