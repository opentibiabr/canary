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

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

// Small effects that keep no values.
namespace conditions {
	// A state that other systems ask for.
	struct PlainState : EffectDefaults { };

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
