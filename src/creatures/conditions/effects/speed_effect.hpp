/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition_support.hpp"
#include "creatures/conditions/effect_context.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
#endif

namespace conditions {
	// The speed of a haste or paralysis when it has no fixed amount.
	struct SpeedFormula {
		float minimumFactor = 0.f;
		float minimumBonus = 0.f;
		float maximumFactor = 0.f;
		float maximumBonus = 0.f;

		// Draws the change of speed for a creature with this base speed.
		[[nodiscard]] int32_t roll(int32_t baseSpeed, bool isParalysis) const;
	};

	struct SpeedEffect {
		static constexpr bool needsCreature = true;

		// The change of speed. When it is 0, the formula decides it.
		int32_t m_amount = 0;
		Unshared<int32_t> m_applied;
		SpeedFormula m_formula;

		void create(int32_t number) {
			m_amount = number;
		}
		bool start(const EffectContext &context);
		void end(const EffectContext &context);
		// Boots with the imbuement against paralysis can refuse the new condition.
		bool admit(const EffectContext &context, const Condition &other, const SpeedEffect &from);
		void renew(const EffectContext &context, const Condition &other, const SpeedEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &owner, Archive &archive) {
			archive.template value<int32_t>(CONDITIONATTR_SPEEDDELTA, self.m_amount);
			archive.template value<float>(CONDITIONATTR_FORMULA_MINA, self.m_formula.minimumFactor);
			archive.template value<float>(CONDITIONATTR_FORMULA_MINB, self.m_formula.minimumBonus);
			archive.template value<float>(CONDITIONATTR_FORMULA_MAXA, self.m_formula.maximumFactor);
			archive.template value<float>(CONDITIONATTR_FORMULA_MAXB, self.m_formula.maximumBonus);
			archive.template property<uint32_t>(CONDITIONATTR_OWNER, owner != 0, owner, [&owner](auto read) {
				owner = read;
				return true;
			});
		}

	private:
		// Chooses the amount if needed and changes the speed by the difference to what was applied before.
		void apply(const EffectContext &context);
	};
} // namespace conditions
