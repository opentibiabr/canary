/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/spell_formulas.hpp"

#include "creatures/players/flat_damage_healing.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cctype>
	#include <cmath>
	#include <limits>
#endif

namespace {
	constexpr int64_t longestCooldown = std::numeric_limits<int32_t>::max();

	std::string_view withoutOuterSpaces(std::string_view text) {
		text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
		text.remove_suffix(text.size() - (text.find_last_not_of(' ') + 1));
		return text;
	}
}

uint32_t SpellFormulas::baseManaCost(uint32_t mana, uint32_t manaPercent, uint32_t maxMana) {
	if (mana != 0) {
		return mana;
	}
	const uint64_t cost = static_cast<uint64_t>(maxMana) * manaPercent / 100;
	return static_cast<uint32_t>(std::min<uint64_t>(cost, std::numeric_limits<uint32_t>::max()));
}

uint32_t SpellFormulas::reducedManaCost(uint32_t base, int64_t reduction) {
	return static_cast<uint32_t>(std::clamp<int64_t>(static_cast<int64_t>(base) - reduction, 0, base));
}

float SpellFormulas::cooldownRate(float configured) {
	if (!std::isfinite(configured) || configured < std::numeric_limits<float>::epsilon()) {
		return 0.1f;
	}
	return configured;
}

int32_t SpellFormulas::ratedCooldown(int32_t cooldown, float rate) {
	return static_cast<int32_t>(std::min(static_cast<double>(cooldown) / rate, static_cast<double>(longestCooldown)));
}

int32_t SpellFormulas::pairedCooldown(int32_t cooldown, float rate) {
	const float duration = static_cast<float>(cooldown) / rate;
	// The conversion of a number that does not fit is undefined.
	if (duration >= static_cast<float>(longestCooldown)) {
		return static_cast<int32_t>(longestCooldown);
	}
	return static_cast<int32_t>(duration);
}

int32_t SpellFormulas::reducedSpellCooldown(uint32_t cooldown, int64_t reduction) {
	if (cooldown == 0) {
		return 0;
	}
	const int64_t full = cooldown;
	return static_cast<int32_t>(std::clamp<int64_t>(std::max(full / 2, full - reduction), 0, longestCooldown));
}

int32_t SpellFormulas::reducedGroupCooldown(uint32_t cooldown, int64_t reduction) {
	if (cooldown == 0) {
		return 0;
	}
	return static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(cooldown) - reduction, 0, longestCooldown));
}

int32_t SpellFormulas::wheelBoost(int32_t regular, int32_t upgraded, WheelSpellGrade_t grade) {
	int32_t boost = 0;
	if (grade >= WheelSpellGrade_t::REGULAR) {
		boost += regular;
	}
	if (grade >= WheelSpellGrade_t::UPGRADED) {
		boost += upgraded;
	}
	return boost;
}

int32_t SpellFormulas::augmentedAmount(int32_t damage, int32_t percent, double augmentableShare) {
	const double factor = percent / 100.0 * augmentableShare;
	return FlatDamageHealing::wholePart(damage * factor);
}

bool SpellFormulas::startsWithWords(std::string_view text, std::string_view words) {
	return text.size() >= words.size() && std::ranges::equal(words, text.substr(0, words.size()), [](unsigned char left, unsigned char right) {
			   return std::tolower(left) == std::tolower(right);
		   });
}

bool SpellFormulas::acceptsTextAfterWords(std::string_view rest, bool hasParameter) {
	return rest.empty() || (hasParameter && rest.size() >= 2 && rest.front() == ' ');
}

std::optional<std::string_view> SpellFormulas::parseParameter(std::string_view rest) {
	const auto opening = rest.find('"', 1);
	if (opening == std::string_view::npos) {
		const auto word = withoutOuterSpaces(rest);
		if (word.find(' ') != std::string_view::npos) {
			return std::nullopt;
		}
		return word;
	}

	const auto start = opening + 1;
	const auto closing = rest.find('"', start);
	if (closing == std::string_view::npos) {
		return rest.substr(start);
	}
	if (closing != rest.find_last_not_of(' ')) {
		return std::nullopt;
	}
	return rest.substr(start, closing - start);
}
