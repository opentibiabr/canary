/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/level_costs.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <limits>
#endif

LevelCosts::LevelCosts(uint32_t base, float multiplier) :
	m_base(base), m_multiplier(multiplier) {
	absl::uint128 total = 0;
	while (m_costs.size() < maxTableSteps) {
		const auto cost = calculateCost(static_cast<uint32_t>(m_costs.size()));
		if (cost == 0) {
			break;
		}
		total += cost;
		m_costs.push_back(cost);
		m_totals.push_back(total);
	}
}

// Each step is calculated from the base. To multiply the step before it would add up the rounding errors and change the costs.
uint64_t LevelCosts::calculateCost(uint32_t step) const noexcept {
	constexpr uint32_t maxExponent = std::numeric_limits<int>::max();
	constexpr double firstTooLarge = 18446744073709551616.0; // 2^64

	const double cost = m_base * std::pow(m_multiplier, static_cast<int>(std::min(step, maxExponent)));
	// Also false when it is not a number.
	const bool isValid = cost >= 1.0 && cost < firstTooLarge;
	return isValid ? static_cast<uint64_t>(cost) : 0;
}

uint64_t LevelCosts::getCostAfterTable(uint32_t step) const noexcept {
	return endsInTable() ? 0 : calculateCost(step);
}

absl::uint128 LevelCosts::getTotalAfterTable(uint32_t step) const noexcept {
	if (endsInTable()) {
		return m_totals.empty() ? absl::uint128(0) : m_totals.back();
	}

	auto total = m_totals.back();
	const uint64_t firstMissing = m_costs.size();
	// The costs only go up or only go down, so equal ends mean that all the steps between them cost the same.
	if (const auto cost = calculateCost(step); cost == m_costs.back()) {
		return total + absl::uint128(cost) * (step - firstMissing + 1);
	}

	for (uint64_t missing = firstMissing; missing <= step; ++missing) {
		const auto cost = calculateCost(static_cast<uint32_t>(missing));
		if (cost == 0) {
			break;
		}
		total += cost;
	}
	return total;
}
