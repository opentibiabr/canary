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
	// Something gained again and again.
	struct Gain {
		uint32_t interval = 0;
		uint32_t amount = 0;
		// The time since the last gain. It continues in a refresh.
		uint32_t waited = 0;

		void wait(uint32_t elapsed);
		void take(const Gain &from) {
			interval = from.interval;
			amount = from.amount;
		}
	};

	// Restores health and mana.
	struct RegenerationEffect : EffectDefaults {
		Gain health { .interval = 1000 };
		Gain mana { .interval = 1000 };

		bool setParameter(const EffectContext &context, int32_t parameter, int32_t value);
		bool start(const EffectContext &context);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		void end(const EffectContext &context);
		void renew(const EffectContext &context, const Condition &other, const RegenerationEffect &from);
		void refreshed(const EffectContext &context);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.template value<uint32_t>(CONDITIONATTR_HEALTHTICKS, self.health.interval);
			archive.template value<uint32_t>(CONDITIONATTR_HEALTHGAIN, self.health.amount);
			archive.template value<uint32_t>(CONDITIONATTR_MANATICKS, self.mana.interval);
			archive.template value<uint32_t>(CONDITIONATTR_MANAGAIN, self.mana.amount);
		}
	};

	// Gives soul points to a player.
	struct SoulEffect : EffectDefaults {
		Gain soul;

		bool setParameter(const EffectContext &context, int32_t parameter, int32_t value);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		void renew(const EffectContext &context, const Condition &other, const SoulEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.template value<uint32_t>(CONDITIONATTR_SOULGAIN, self.soul.amount);
			archive.template value<uint32_t>(CONDITIONATTR_SOULTICKS, self.soul.interval);
		}
	};
} // namespace conditions
