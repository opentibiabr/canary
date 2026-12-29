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
	#include <vector>
#endif

namespace conditions {
	// The sizes of the hits that spread a total damage, from the first hit down to 1. They are positive.
	[[nodiscard]] std::vector<int32_t> generateDamageHits(int32_t total, int32_t firstHit);

	// Equal hits in a row. Only the first one can have a time left that is different from the interval.
	struct HitRun {
		int32_t timeLeft = 0;
		int32_t value = 0;
		int32_t interval = 0;
		int32_t count = 1;
	};

	// Damage over time. A negative value is damage and a positive value restores health.
	struct DamageEffect {
		static constexpr bool needsCreature = true;
		static constexpr int32_t minimumInterval = 1000;

		int32_t m_minimum = 0;
		int32_t m_maximum = 0;
		int32_t m_firstHit = 0;
		int32_t m_interval = 2000;
		// When it is not 0, the same hit happens again and again and the list is ignored.
		int32_t m_periodicValue = 0;
		// The time since the last periodic hit. It continues in a refresh.
		int32_t m_periodicWaited = 0;
		std::vector<HitRun> m_hits;
		SpellType_t m_source = SPELL_UNDEFINED;
		bool m_delayed = false;
		bool m_fromField = false;
		bool m_forceUpdate = false;

		bool setParameter(const EffectContext &context, int32_t parameter, int32_t value);
		// Adds hits from a script. Returns false when they are refused.
		bool addHits(const EffectContext &context, int32_t rounds, int32_t hitInterval, int32_t value);
		// Receives a SpellType_t. Returns false when the number is not one of them.
		bool setSource(uint8_t newSource);
		// The size of the damage that remains.
		[[nodiscard]] int32_t total() const;

		bool start(const EffectContext &context);
		Clock tick(const EffectContext &context, uint32_t elapsed);
		bool admit(const EffectContext &context, const Condition &other, const DamageEffect &from);
		void renew(const EffectContext &context, const Condition &other, const DamageEffect &from);
		void loaded(const EffectContext &context);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &owner, Archive &archive) {
			archive.template value<uint8_t>(CONDITIONATTR_DELAYED, self.m_delayed);
			archive.template value<int32_t>(CONDITIONATTR_PERIODDAMAGE, self.m_periodicValue);
			archive.template property<uint32_t>(CONDITIONATTR_OWNER, owner != 0, owner, [&owner](auto read) {
				owner = read;
				return true;
			});
			archive.template property<uint8_t>(CONDITIONATTR_SOURCE_SPELL_TYPE, self.m_source != SPELL_UNDEFINED, self.m_source, [&self](auto read) {
				return self.setSource(read);
			});
			archive.template each<int32_t, int32_t, int32_t>(
				CONDITIONATTR_INTERVALDATA,
				[&self](auto &&write) {
					for (const HitRun &run : self.m_hits) {
						int32_t timeLeft = run.timeLeft;
						for (int32_t number = 0; number < run.count; ++number) {
							write(timeLeft, run.value, run.interval);
							timeLeft = run.interval;
						}
					}
				},
				[&self](size_t, auto timeLeft, auto value, auto hitInterval) { self.append(timeLeft, value, hitInterval); }
			);
		}

	private:
		void append(int32_t timeLeft, int32_t value, int32_t hitInterval, int32_t count = 1);
		void dropFirst();
		// Makes the list from the minimum, maximum and start values. Returns false when the total is 0.
		bool generate(const EffectContext &context);
		// The hit that happens at once, at the start or at a refresh.
		bool hitNow(const EffectContext &context);
		// The attacker is null when it is not a player.
		[[nodiscard]] CombatDamage prepare(const EffectContext &context, int32_t value, const std::shared_ptr<Player> &attacker) const;
		bool hit(const EffectContext &context, int32_t value, bool laterHit) const;
	};
} // namespace conditions
