/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/look_effect.hpp"

#include "config/configmanager.hpp"
#include "creatures/conditions/condition_set.hpp"
#include "creatures/creature.hpp"
#include "creatures/monsters/monsters.hpp"
#include "game/game.hpp"
#include "lib/logging/logger.hpp"

namespace conditions {
	namespace {
		// A creature look that the client does not know can crash it. Items and empty looks have no look type.
		bool isSafe(const Outfit_t &look) {
			if (look.lookType == 0 || !g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS) || g_game().isLookTypeRegistered(look.lookType)) {
				return true;
			}
			g_logger().warn("[{}] the look type {} is not registered", __FUNCTION__, look.lookType);
			return false;
		}

		// The look of a monster, or nothing when it cannot be used.
		std::optional<Outfit_t> safeMonsterLook(const std::string &name) {
			const auto monster = g_monsters().getMonsterType(name);
			if (!monster) {
				g_logger().error("[{}] the monster {} does not exist", __FUNCTION__, name);
				return std::nullopt;
			}
			return isSafe(monster->info.outfit) ? std::optional(monster->info.outfit) : std::nullopt;
		}
	}

	void LookEffect::useMonster(const std::string &name, const Outfit_t &monsterLook) {
		m_monsterName = name;
		m_look = monsterLook;
		m_lookFromMonster = true;
	}

	void LookEffect::useGivenLook(const Outfit_t &newLook) {
		setLook(newLook);
		m_monsterName.clear();
	}

	void LookEffect::show(const EffectContext &context) const {
		const bool wasRunning = context.running();
		g_game().internalCreatureChangeOutfit(context.creature(), m_look);
		if (!wasRunning || context.running()) {
			return;
		}
		// The outfit event runs before the look changes, and it removed this condition. Take the look back.
		auto* set = context.set();
		if (set && set->restore(context.creature(), context.type())) {
			return;
		}
		end(context);
		// The event of the default look can add another outfit condition.
		if (set) {
			set->restore(context.creature(), context.type());
		}
	}

	bool LookEffect::start(const EffectContext &context) {
		if (!hasGivenLook() && !m_monsterName.empty()) {
			const auto monsterLook = safeMonsterLook(m_monsterName);
			if (!monsterLook) {
				return false;
			}
			useMonster(m_monsterName, *monsterLook);
		} else {
			if (!isSafe(m_look)) {
				return false;
			}
			m_monsterName.clear();
		}
		g_game().internalCreatureChangeOutfit(context.creature(), m_look);
		return true;
	}

	void LookEffect::end(const EffectContext &context) const {
		g_game().internalCreatureChangeOutfit(context.creature(), context.creature()->getDefaultOutfit());
	}

	void LookEffect::restore(const EffectContext &context) const {
		show(context);
	}

	bool LookEffect::admit(const EffectContext &, const Condition &, const LookEffect &from) {
		if (bringsNewMonster(from)) {
			return safeMonsterLook(from.m_monsterName).has_value();
		}
		return !from.hasGivenLook() || isSafe(from.m_look);
	}

	void LookEffect::renew(const EffectContext &context, const Condition &, const LookEffect &from) {
		if (bringsNewMonster(from)) {
			if (const auto monsterLook = safeMonsterLook(from.m_monsterName)) {
				useMonster(from.m_monsterName, *monsterLook);
			}
		} else if (from.hasGivenLook()) {
			useGivenLook(from.m_look);
		}
		show(context);
	}
} // namespace conditions
