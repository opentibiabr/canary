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

namespace conditions {
	// A light that gets weaker until the condition ends.
	struct LightEffect : EffectDefaults {
		static constexpr bool needsCreature = true;

		uint32_t sinceLastChange = 0;
		uint32_t interval = 0;
		uint8_t level = 0;
		uint8_t color = 0;

		// The level is in the low byte and the color in the next one.
		void create(int32_t number);
		bool setParameter(const EffectContext &context, int32_t parameter, int32_t value);
		bool start(const EffectContext &context);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		void end(const EffectContext &context);
		void renew(const EffectContext &context, const Condition &other, const LightEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.template value<uint32_t>(CONDITIONATTR_LIGHTCOLOR, self.color);
			archive.template value<uint32_t>(CONDITIONATTR_LIGHTLEVEL, self.level);
			archive.template value<uint32_t>(CONDITIONATTR_LIGHTTICKS, self.sinceLastChange);
			archive.template value<uint32_t>(CONDITIONATTR_LIGHTINTERVAL, self.interval);
		}
	};
} // namespace conditions
