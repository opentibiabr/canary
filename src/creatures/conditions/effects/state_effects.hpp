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
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <optional>
#endif

// Small effects that keep no values.
namespace conditions {
	// A state that other systems ask for.
	struct PlainState : EffectDefaults { };

	// The rolls of a drunk step go from 0 to this one.
	inline constexpr int32_t lastDrunkRoll = 60;

	// Where a drunk creature goes when it stumbles, or nothing when it walks well. One roll goes to each side, one keeps the
	// way it wanted, and the others are steady. The roll is never negative.
	[[nodiscard]] constexpr std::optional<Direction> drunkStep(Direction wanted, int32_t roll) {
		constexpr std::array sides { DIRECTION_NORTH, DIRECTION_EAST, DIRECTION_SOUTH, DIRECTION_WEST };
		const auto side = static_cast<size_t>(roll);
		if (side > sides.size()) {
			return std::nullopt;
		}
		return side < sides.size() ? sides[side] : wanted;
	}

	// The state of the Monk vocation. The client is told when it starts and when it ends.
	struct SereneEffect : EffectDefaults {
		bool start(const EffectContext &context);
		void end(const EffectContext &context);
	};

	// The creature disappears. It appears again when no other condition hides it.
	struct InvisibleEffect : EffectDefaults {
		bool start(const EffectContext &context);
		void end(const EffectContext &context);
	};

	// Tells the client the remaining time of a spell or of a group of spells.
	struct CooldownEffect : EffectDefaults {
		bool start(const EffectContext &context);
		void renew(const EffectContext &context, const Condition &, const CooldownEffect &);
	};
} // namespace conditions
