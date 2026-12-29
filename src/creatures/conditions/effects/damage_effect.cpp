/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/damage_effect.hpp"

#include "creatures/combat/combat.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_damage.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <tuple>
#endif

namespace conditions {
	namespace {
		// No list needs more hits than this. It only protects the server from absurd values of a script.
		constexpr int64_t maximumHits = 1'000'000;

		// The sum before and after one more hit can be equally far from the goal. Then the rounding of 32-bit numbers decides.
		// It must stay like this, or the same damage would have another number of hits.
		bool isTieWonByNext(int64_t goal, int64_t sum, int64_t value) {
			if (2 * (goal - sum) != value) {
				return false;
			}
			// The two parts would add up to exactly 2. Below it, the part after the hit is the nearest to 1.
			const auto partOfGoal = [goal](int64_t reached) {
				return static_cast<double>(static_cast<float>(reached) / static_cast<float>(goal));
			};
			return partOfGoal(sum) + partOfGoal(sum + value) < 2.0;
		}

		// Calls "add" with each value and how many times it is used.
		template <typename Add>
		void spreadDamage(int32_t total, int32_t firstHit, Add &&add) {
			if (total <= 0 || firstHit <= 0) {
				return;
			}
			int64_t sum = 0;
			int64_t hitCount = 0;
			for (int64_t value = firstHit, step = 1; value > 0 && hitCount < maximumHits; --value, ++step) {
				const int64_t goal = step * total / firstHit;
				// One more hit helps while the distance to the goal is more than half of the value. So this is
				// ceil((2 * missing - value) / (2 * value)), and at least 1.
				const int64_t excess = 2 * (goal - sum) - value;
				int64_t count = excess <= 0 ? 1 : std::max<int64_t>(1, (excess + 2 * value - 1) / (2 * value));
				if (isTieWonByNext(goal, sum + value * count, value)) {
					++count;
				}
				count = std::min(maximumHits - hitCount, count);
				add(static_cast<int32_t>(value), static_cast<int32_t>(count));
				sum += value * count;
				hitCount += count;
			}
		}

		enum class Ground : uint8_t {
			NoField,
			SameDamage,
			OtherDamage,
		};

		Ground groundUnder(const std::shared_ptr<Creature> &creature, CombatType_t damageType) {
			const auto tile = creature->getTile();
			const auto field = tile ? tile->getFieldItem() : nullptr;
			if (!field) {
				return Ground::NoField;
			}
			return field->getCombatType() == damageType ? Ground::SameDamage : Ground::OtherDamage;
		}

		bool canHurt(const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Creature> &target) {
			return target->isAttackable() && Combat::canDoCombat(attacker, target, true) == RETURNVALUE_NOERROR;
		}

		void showNothingHappened(const std::shared_ptr<Creature> &target) {
			const bool isHidden = target->isInGhostMode() || target->getNpc();
			if (!isHidden) {
				g_game().addMagicEffect(target->getPosition(), CONST_ME_POFF);
			}
		}

		int32_t subtractTime(int32_t time, uint32_t elapsed) {
			return saturate<int32_t>(static_cast<int64_t>(time) - elapsed);
		}
	}

	std::vector<int32_t> generateDamageHits(int32_t total, int32_t firstHit) {
		std::vector<int32_t> result;
		spreadDamage(total, firstHit, [&result](int32_t value, int32_t count) {
			result.insert(result.end(), static_cast<size_t>(count), value);
		});
		return result;
	}

	bool DamageEffect::setParameter(const EffectContext &, int32_t parameter, int32_t value) {
		switch (parameter) {
			case CONDITION_PARAM_DELAYED:
				delayed = value != 0;
				return true;
			case CONDITION_PARAM_MINVALUE:
				minimum = magnitude(value);
				return true;
			case CONDITION_PARAM_MAXVALUE:
				maximum = magnitude(value);
				return true;
			case CONDITION_PARAM_STARTVALUE:
				firstHit = magnitude(value);
				return true;
			case CONDITION_PARAM_TICKINTERVAL:
				interval = magnitude(value);
				return true;
			case CONDITION_PARAM_FORCEUPDATE:
				forceUpdate = value != 0;
				return true;
			case CONDITION_PARAM_PERIODICDAMAGE:
				periodicValue = value;
				return true;
			case CONDITION_PARAM_FIELD:
				fromField = value != 0;
				return true;
			default:
				return false;
		}
	}

	bool DamageEffect::addHits(const EffectContext &context, int32_t rounds, int32_t hitInterval, int32_t value) {
		hitInterval = std::max(hitInterval, minimumInterval);
		if (rounds == -1) {
			periodicValue = value;
			interval = hitInterval;
			context.setDuration(-1);
			return true;
		}
		if (periodicValue > 0) {
			return false;
		}
		if (rounds > 0) {
			// Hits after the longest possible duration can never happen.
			rounds = std::min(rounds, std::numeric_limits<int32_t>::max() / hitInterval);
			append(hitInterval, value, hitInterval, rounds);
			context.extendDuration(static_cast<int64_t>(hitInterval) * rounds);
		}
		return true;
	}

	bool DamageEffect::setSource(uint8_t newSource) {
		if (newSource != SPELL_UNDEFINED && newSource != SPELL_INSTANT && newSource != SPELL_RUNE) {
			return false;
		}
		source = static_cast<SpellType_t>(newSource);
		return true;
	}

	int32_t DamageEffect::total() const {
		if (hits.empty()) {
			return magnitude(minimum + (static_cast<int64_t>(maximum) - minimum) / 2);
		}
		int64_t sum = 0;
		for (const HitRun &run : hits) {
			// The limits only matter for absurd values. They keep the sum inside 64 bits.
			sum = std::clamp<int64_t>(sum + static_cast<int64_t>(run.value) * run.count, -(int64_t { 1 } << 62), int64_t { 1 } << 62);
		}
		return magnitude(sum);
	}

	void DamageEffect::append(int32_t timeLeft, int32_t value, int32_t hitInterval, int32_t count) {
		if (!hits.empty()) {
			HitRun &last = hits.back();
			if (last.value == value && last.interval == hitInterval && timeLeft == hitInterval && last.count <= std::numeric_limits<int32_t>::max() - count) {
				last.count += count;
				return;
			}
		}
		hits.push_back({ timeLeft, value, hitInterval, count });
	}

	void DamageEffect::dropFirst() {
		HitRun &first = hits.front();
		if (--first.count > 0) {
			first.timeLeft = first.interval;
		} else {
			hits.erase(hits.begin());
		}
	}

	bool DamageEffect::generate(const EffectContext &context) {
		const int32_t amount = uniform_random(std::min(minimum, maximum), std::max(minimum, maximum));
		if (amount <= 0) {
			return false;
		}
		const int32_t first = firstHit != 0 ? std::min(firstHit, maximum) : (amount - 1) / 20 + 1;
		const int32_t hitInterval = std::max(interval, minimumInterval);
		int64_t time = 0;
		spreadDamage(amount, first, [&](int32_t value, int32_t count) {
			append(hitInterval, -value, hitInterval, count);
			time += static_cast<int64_t>(hitInterval) * count;
		});
		context.setDuration(saturate<int32_t>(time));
		return !hits.empty();
	}

	bool DamageEffect::start(const EffectContext &context) {
		if (periodicValue == 0 && hits.empty() && !generate(context)) {
			return false;
		}
		return delayed || hitNow(context);
	}

	bool DamageEffect::hitNow(const EffectContext &context) {
		if (periodicValue != 0) {
			return hit(context, periodicValue, false);
		}
		const int32_t value = hits.front().value;
		if (!context.isPermanent()) {
			dropFirst();
		}
		return hit(context, value, false);
	}

	Clock DamageEffect::tick(const EffectContext &context, uint32_t elapsed) {
		// The values change before the hit, because the hit can refresh or remove this condition.
		if (periodicValue != 0) {
			periodicWaited = saturate<int32_t>(static_cast<int64_t>(periodicWaited) + elapsed);
			if (periodicWaited >= interval) {
				periodicWaited = 0;
				hit(context, periodicValue, true);
			}
			return Clock::Runs;
		}
		if (hits.empty()) {
			return Clock::Runs;
		}

		const Ground ground = groundUnder(context.creature(), damageOf(context.type()));
		const Clock clock = ground == Ground::SameDamage ? Clock::Stands : Clock::Runs;
		HitRun &first = hits.front();
		first.timeLeft = subtractTime(first.timeLeft, elapsed);
		if (first.timeLeft > 0) {
			return clock;
		}

		const int32_t value = first.value;
		const bool repeats = ground == Ground::SameDamage || (context.isPermanent() && ground == Ground::NoField);
		if (repeats) {
			first.timeLeft = first.interval;
		} else {
			dropFirst();
		}
		hit(context, value, true);
		return clock;
	}

	bool DamageEffect::admit(const EffectContext &context, const Condition &other, const DamageEffect &from) {
		if (from.forceUpdate) {
			return true;
		}
		return from.total() > total() && !(context.isPermanent() && other.getDuration() > 0);
	}

	void DamageEffect::renew(const EffectContext &context, const Condition &other, const DamageEffect &from) {
		// The next hit keeps its time, and the way this condition was started does not change.
		const int32_t wait = hits.empty() ? from.interval : hits.front().timeLeft;
		const auto kept = std::tuple { periodicWaited, delayed, fromField, forceUpdate };
		*this = from;
		std::tie(periodicWaited, delayed, fromField, forceUpdate) = kept;
		context.setOwner(other.getOwner());

		const bool hasDamage = periodicValue != 0 || !hits.empty() || generate(context);
		if (!hasDamage) {
			context.setDuration(0);
			return;
		}
		if (!hits.empty()) {
			hits.front().timeLeft = wait;
		}
		if (!delayed) {
			hitNow(context);
		}
	}

	void DamageEffect::loaded(const EffectContext &context) {
		int64_t time = 0;
		for (const HitRun &run : hits) {
			time = saturate<int32_t>(time + static_cast<int64_t>(run.interval) * run.count);
		}
		if (!hits.empty()) {
			context.setDuration(static_cast<int32_t>(time));
		}
	}

	CombatDamage DamageEffect::prepare(const EffectContext &context, int32_t value, const std::shared_ptr<Player> &attacker) const {
		const bool isFieldOfPlayer = fromField && attacker && context.player();
		CombatDamage damage;
		damage.origin = ORIGIN_CONDITION;
		damage.primary.type = damageOf(context.type());
		// Fields hurt less between players.
		damage.primary.value = isFieldOfPlayer ? static_cast<int32_t>(divideRounded(value, 2)) : value;
		if (attacker && source != SPELL_UNDEFINED) {
			damage.damageMultiplier += attacker->getVirtuePartyBonusPercent(VOCATION_SORCERER_CIP);
		}
		return damage;
	}

	bool DamageEffect::hit(const EffectContext &context, int32_t value, bool laterHit) const {
		const auto attacker = findOwner(context.owner());
		const auto player = attacker ? attacker->getPlayer() : nullptr;
		const auto &target = context.creature();
		if (target->isSuppress(context.type(), player != nullptr)) {
			return true;
		}
		CombatDamage damage = prepare(context, value, player);
		if (!canHurt(attacker, target)) {
			showNothingHappened(target);
			return false;
		}
		if (g_game().combatBlockHit(damage, attacker, target, false, false, fromField, laterHit)) {
			return false;
		}
		context.playTickSound();
		return g_game().combatChangeHealth(attacker, target, damage);
	}
} // namespace conditions
