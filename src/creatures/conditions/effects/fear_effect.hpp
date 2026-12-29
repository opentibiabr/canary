/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/effect_context.hpp"
#include "game/movement/position.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <vector>
#endif

namespace conditions {
	// A player runs away from the position of the caster.
	struct FearEffect {
		Position m_caster;
		Direction m_direction = DIRECTION_NONE;

		bool start(const EffectContext &context);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		void end(const EffectContext &context);

		// Makes the player take the path, if there is still fear.
		static void walk(uint32_t playerId, const std::vector<Direction> &path);
	};
} // namespace conditions
