/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/players/components/wheel/wheel_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <optional>
	#include <string_view>
#endif

/// The numbers and the text rules of the spells. Nothing here knows a player or a spell.
namespace SpellFormulas {
	/// A fixed cost wins. A percent of the maximum is only for a spell without one.
	[[nodiscard]] uint32_t baseManaCost(uint32_t mana, uint32_t manaPercent, uint32_t maxMana);
	/// A reduction never takes the cost below zero, and a negative one never raises it.
	[[nodiscard]] uint32_t reducedManaCost(uint32_t base, int64_t reduction);

	/// The rate of the configuration, or 0.1 when it cannot divide.
	[[nodiscard]] float cooldownRate(float configured);
	/// The duration that the player really waits.
	[[nodiscard]] int32_t ratedCooldown(int32_t cooldown, float rate);
	/// For the other spell of a pair that shares its cooldown. It divides with less precision than the rest.
	[[nodiscard]] int32_t pairedCooldown(int32_t cooldown, float rate);

	/// The cooldown of one spell never gets shorter than half of it.
	[[nodiscard]] int32_t reducedSpellCooldown(uint32_t cooldown, int64_t reduction);
	[[nodiscard]] int32_t reducedGroupCooldown(uint32_t cooldown, int64_t reduction);

	/// The upgraded grade includes the value of the regular one.
	[[nodiscard]] int32_t wheelBoost(int32_t regular, int32_t upgraded, WheelSpellGrade_t grade);

	/// What an augment adds to one damage component. The share is the part of the damage that augments can raise.
	[[nodiscard]] int32_t augmentedAmount(int32_t damage, int32_t percent, double augmentableShare);

	/// Without looking at the case.
	[[nodiscard]] bool startsWithWords(std::string_view text, std::string_view words);
	/// If what comes after the words still lets the text be that spell.
	[[nodiscard]] bool acceptsTextAfterWords(std::string_view rest, bool hasParameter);
	/// The parameter in the text after the words, which is empty or starts with a space. Nothing when the text is only chat.
	[[nodiscard]] std::optional<std::string_view> parseParameter(std::string_view rest);
}
