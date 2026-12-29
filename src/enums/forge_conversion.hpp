/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <cstdint>

namespace ForgeDustLimit {
	inline constexpr uint64_t BASE = 100;
	inline constexpr uint64_t INCREASE = 20;
	inline constexpr uint64_t MAXIMUM = 4600;
	inline constexpr uint64_t BASE_UPGRADE_COST = 25;
}

enum class ForgeAction_t : uint8_t {
	FUSION = 0,
	TRANSFER = 1,
	DUSTTOSLIVERS = 2,
	SLIVERSTOCORES = 3,
	INCREASELIMIT = 4
};
