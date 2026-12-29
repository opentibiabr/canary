/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/state_effects.hpp"

#include "creatures/conditions/condition_set.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
#endif

namespace conditions {
	namespace {
		void sendSerenity(const EffectContext &context, bool active) {
			if (const auto player = context.player()) {
				player->sendMonkData(MonkData_t::Serenity, active ? 1 : 0);
			}
		}

		void sendCooldown(const EffectContext &context) {
			const uint32_t subId = context.subId();
			if (subId == 0 || context.duration() <= 0) {
				return;
			}
			const auto player = context.player();
			if (!player) {
				return;
			}
			const auto time = static_cast<uint32_t>(context.duration());
			if (context.type() == CONDITION_SPELLCOOLDOWN) {
				if (subId <= std::numeric_limits<uint16_t>::max()) {
					player->sendSpellCooldown(static_cast<uint16_t>(subId), time);
				}
			} else if (subId <= std::numeric_limits<uint8_t>::max()) {
				player->sendSpellGroupCooldown(static_cast<SpellGroup_t>(subId), time);
			}
		}
	}

	bool SereneEffect::start(const EffectContext &context) const {
		sendSerenity(context, true);
		return true;
	}

	void SereneEffect::end(const EffectContext &context) const {
		sendSerenity(context, false);
	}

	bool InvisibleEffect::start(const EffectContext &context) const {
		g_game().internalCreatureChangeVisible(context.creature(), false);
		return true;
	}

	void InvisibleEffect::end(const EffectContext &context) const {
		if (!context.set() || !context.set()->contains(CONDITION_INVISIBLE)) {
			g_game().internalCreatureChangeVisible(context.creature(), true);
		}
	}

	bool CooldownEffect::start(const EffectContext &context) const {
		sendCooldown(context);
		return true;
	}

	void CooldownEffect::renew(const EffectContext &context, const Condition &, const CooldownEffect &) const {
		sendCooldown(context);
	}
} // namespace conditions
