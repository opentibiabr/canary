/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effect_context.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"

namespace conditions {
	std::shared_ptr<Player> EffectContext::player() const {
		return m_creature ? m_creature->getPlayer() : nullptr;
	}

	bool EffectContext::running() const {
		return m_condition.isRunning();
	}

	ConditionType_t EffectContext::type() const {
		return m_condition.getType();
	}

	uint32_t EffectContext::subId() const {
		return m_condition.getSubId();
	}

	bool EffectContext::isBuff() const {
		return m_condition.isBuff();
	}

	int32_t EffectContext::duration() const {
		return m_condition.getDuration();
	}

	bool EffectContext::isPermanent() const {
		return m_condition.isPermanent();
	}

	void EffectContext::setDuration(int32_t duration) const {
		m_condition.setDuration(duration);
	}

	void EffectContext::extendDuration(int64_t time) const {
		m_condition.extendDuration(time);
	}

	uint32_t EffectContext::owner() const {
		return m_condition.getOwner();
	}

	void EffectContext::setOwner(uint32_t owner) const {
		m_condition.m_owner = owner;
	}

	uint8_t EffectContext::drainBodyStage() const {
		return m_condition.m_drainBodyStage;
	}

	void EffectContext::playTickSound() const {
		Condition::playSound(m_creature, m_condition.m_tickSound);
	}

	std::shared_ptr<Creature> findOwner(uint32_t owner) {
		if (owner == 0) {
			return nullptr;
		}
		if (auto player = g_game().getPlayerByGUID(owner)) {
			return player;
		}
		return g_game().getCreatureByID(owner);
	}
} // namespace conditions
