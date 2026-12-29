/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/mana_shield_effect.hpp"

#include "creatures/players/player.hpp"

namespace conditions {
	namespace {
		void setShield(const EffectContext &context, uint32_t value) {
			context.creature()->setManaShield(value);
			context.creature()->setMaxManaShield(value);
			if (const auto player = context.player()) {
				player->sendStats();
			}
		}
	}

	bool ManaShieldEffect::start(const EffectContext &context) {
		setShield(context, capacity);
		return true;
	}

	void ManaShieldEffect::end(const EffectContext &context) {
		setShield(context, 0);
	}

	void ManaShieldEffect::renew(const EffectContext &context, const Condition &, const ManaShieldEffect &from) {
		capacity = from.capacity;
		setShield(context, 0);
		if (context.running()) {
			setShield(context, capacity);
		}
	}
} // namespace conditions
