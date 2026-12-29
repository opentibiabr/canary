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
	#include <algorithm>
	#include <cstdint>
#endif

namespace conditions {
	// Damage is taken from the mana, with a limit when there is a capacity.
	struct ManaShieldEffect {
		static constexpr bool needsCreature = true;

		uint32_t m_capacity = 0;

		bool setParameter(const EffectContext &, int32_t parameter, int32_t value) {
			if (parameter != CONDITION_PARAM_MANASHIELD) {
				return false;
			}
			m_capacity = static_cast<uint32_t>(value);
			return true;
		}
		bool start(const EffectContext &context) const;
		void end(const EffectContext &context) const;
		void renew(const EffectContext &context, const Condition &other, const ManaShieldEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.template value<uint32_t>(CONDITIONATTR_MANASHIELD, self.m_capacity);
		}

		[[nodiscard]] PlayerIcon icon(PlayerIcon fromRule) const {
			return m_capacity > 0 ? PlayerIcon::NewManaShield : fromRule;
		}
	};
} // namespace conditions
