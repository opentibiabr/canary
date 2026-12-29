/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/speed_effect.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_set.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
#endif

namespace conditions {
	namespace {
		constexpr int32_t slowestSpeed = 40;
		// Keeps the difference between two amounts inside 32 bits.
		constexpr int32_t largestChange = std::numeric_limits<int32_t>::max() / 2;

		// The best values of all the imbuements against paralysis of a player.
		struct Deflection {
			bool inPlayerFights = false;
			int32_t chance = 0;
		};

		int32_t deflectionChance(const Imbuement &imbuement) {
			if (imbuement.paralysisRemoveChance != 0) {
				return imbuement.paralysisRemoveChance;
			}
			switch (imbuement.getBaseID()) {
				case 1:
					return 15;
				case 2:
					return 25;
				case 3:
					return 50;
				default:
					return 0;
			}
		}

		Deflection deflectionOf(const Player &player) {
			Deflection result;
			const auto boots = player.getInventoryItem(CONST_SLOT_FEET);
			if (!boots) {
				return result;
			}
			for (uint8_t slot = 0; slot < boots->getImbuementSlot(); ++slot) {
				ImbuementInfo info;
				if (!boots->getImbuementInfo(slot, &info) || !info.imbuement || info.imbuement->getCategory() != IMBUEMENT_PARALYSIS_DEFLECTION) {
					continue;
				}
				result.inPlayerFights = result.inPlayerFights || info.imbuement->pvpParalysisDeflect;
				result.chance = std::max(result.chance, deflectionChance(*info.imbuement));
			}
			return result;
		}
	}

	int32_t SpeedFormula::roll(int32_t baseSpeed, bool isParalysis) const {
		const auto reference = static_cast<float>(baseSpeed - slowestSpeed);
		const int32_t minimum = truncateToInt(minimumFactor * reference + minimumBonus);
		const int32_t maximum = truncateToInt(maximumFactor * reference + maximumBonus);
		const int64_t drawn = uniform_random(std::min(minimum, maximum), std::max(minimum, maximum));
		int64_t change = drawn - baseSpeed;
		if (isParalysis) {
			change = std::max<int64_t>(change, slowestSpeed - baseSpeed);
		}
		return saturate<int32_t>(change);
	}

	void SpeedEffect::apply(const EffectContext &context) {
		if (amount == 0) {
			amount = formula.roll(context.creature()->getBaseSpeed(), context.type() == CONDITION_PARALYZE);
		}
		if (!context.running()) {
			return;
		}
		const int32_t next = std::clamp(amount, -largestChange, largestChange);
		const int32_t difference = next - applied.value;
		applied.value = next;
		if (difference != 0) {
			g_game().changeSpeed(context.creature(), difference);
		}
	}

	bool SpeedEffect::start(const EffectContext &context) {
		apply(context);
		return true;
	}

	void SpeedEffect::end(const EffectContext &context) {
		if (const int32_t change = applied.take(); change != 0) {
			g_game().changeSpeed(context.creature(), -change);
		}
	}

	bool SpeedEffect::admit(const EffectContext &context, const Condition &other, const SpeedEffect &) {
		const auto player = context.type() == CONDITION_PARALYZE ? context.player() : nullptr;
		if (!player || !context.set()) {
			return true;
		}
		const Deflection deflection = deflectionOf(*player);
		if (deflection.chance == 0 && !deflection.inPlayerFights) {
			return true;
		}

		const auto attacker = findOwner(other.getOwner());
		const auto attackerPlayer = attacker ? attacker->getPlayer() : nullptr;
		const bool returned = deflection.inPlayerFights && attackerPlayer;
		if (returned && !deflectionOf(*attackerPlayer).inPlayerFights) {
			const auto copy = other.clone();
			copy->setParameter(CONDITION_PARAM_OWNER, 0);
			attackerPlayer->addCondition(copy);
		}

		if (deflection.chance > 0 && uniform_random(1, 100) <= deflection.chance) {
			context.set()->remove(context.creature(), CONDITION_PARALYZE);
			player->sendTextMessage(MESSAGE_EVENT_ADVANCE, "You are unparalyzed by vibrancy.");
			return false;
		}
		return !returned;
	}

	void SpeedEffect::renew(const EffectContext &context, const Condition &, const SpeedEffect &from) {
		amount = from.amount;
		formula = from.formula;
		apply(context);
	}
} // namespace conditions
