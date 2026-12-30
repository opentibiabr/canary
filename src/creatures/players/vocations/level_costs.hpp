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
	#include <cstddef>
	#include <cstdint>
	#include <vector>

	#include <absl/numeric/int128.h>
#endif

// The price of each step of a progression that grows by a factor: step 0 costs the base, and step N costs base * multiplier^N,
// without the decimals.
//
// The first step whose cost is 0, is not a number or does not fit in 64 bits ends the progression. From there on every cost is 0,
// which the callers read as "there is no next level".
//
// Everything is calculated at construction, so on the hot path a question is one comparison and one read.
class LevelCosts {
public:
	// A progression without steps.
	LevelCosts() = default;
	LevelCosts(uint32_t base, float multiplier);

	[[nodiscard]] uint64_t getCost(uint32_t step) const noexcept {
		return step < m_costs.size() ? m_costs[step] : getCostAfterTable(step);
	}

	// The sum of the costs from step 0 to this one, also included.
	[[nodiscard]] absl::uint128 getTotal(uint32_t step) const noexcept {
		return step < m_totals.size() ? m_totals[step] : getTotalAfterTable(step);
	}

private:
	// With a multiplier near 1 the progression has millions of steps, or never ends. Only these are kept.
	static constexpr size_t maxTableSteps = 1000;

	[[nodiscard]] bool endsInTable() const noexcept {
		return m_costs.size() < maxTableSteps;
	}

	[[nodiscard]] uint64_t calculateCost(uint32_t step) const noexcept;
	[[nodiscard]] uint64_t getCostAfterTable(uint32_t step) const noexcept;
	[[nodiscard]] absl::uint128 getTotalAfterTable(uint32_t step) const noexcept;

	double m_base = 0.0;
	double m_multiplier = 0.0;
	std::vector<uint64_t> m_costs;
	std::vector<absl::uint128> m_totals;
};
