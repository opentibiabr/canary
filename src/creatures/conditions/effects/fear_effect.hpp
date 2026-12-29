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
#endif

namespace conditions {
	// A player runs away from the position of the caster.
	struct FearEffect : EffectDefaults {
		Position caster;
		Direction direction = DIRECTION_NONE;

		bool start(const EffectContext &context);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		void end(const EffectContext &context);
	};
} // namespace conditions
