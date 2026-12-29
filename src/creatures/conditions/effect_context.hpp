/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"
#include "enums/player_icons.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
#endif

class Condition;
class ConditionSet;
class Creature;
class Player;

namespace conditions {
	// What an effect can see and do outside its own values: the condition it belongs to, the creature and its set.
	// The creature and the set can be null in a refresh made outside a set.
	class EffectContext {
	public:
		EffectContext(Condition &condition, const std::shared_ptr<Creature> &creature, ConditionSet* set) :
			m_condition(condition), m_creature(creature), m_set(set) { }

		[[nodiscard]] const std::shared_ptr<Creature> &creature() const {
			return m_creature;
		}
		// The creature as a player, or null.
		[[nodiscard]] std::shared_ptr<Player> player() const;
		[[nodiscard]] ConditionSet* set() const {
			return m_set;
		}

		// False after the condition left the creature. Ask it again after any call to the server.
		[[nodiscard]] bool running() const;

		[[nodiscard]] ConditionType_t type() const;
		[[nodiscard]] uint32_t subId() const;
		[[nodiscard]] bool isBuff() const;

		[[nodiscard]] int32_t duration() const;
		[[nodiscard]] bool isPermanent() const;
		void setDuration(int32_t duration) const;
		// Adds time to the duration, except to a permanent one.
		void extendDuration(int64_t time) const;

		[[nodiscard]] uint32_t owner() const;
		void setOwner(uint32_t owner) const;

		[[nodiscard]] uint8_t drainBodyStage() const;

		void playTickSound() const;

	private:
		Condition &m_condition;
		const std::shared_ptr<Creature> &m_creature;
		ConditionSet* m_set;
	};

	// The creature behind an owner id: first a player, then any creature. It can be null.
	[[nodiscard]] std::shared_ptr<Creature> findOwner(uint32_t owner);

	// What happens with the time of the condition after its effect ran.
	enum class Clock : uint8_t {
		Runs,
		// Neither the remaining time nor the time until the end decreases.
		Stands,
	};
} // namespace conditions
