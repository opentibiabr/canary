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
	#include <array>
	#include <limits>
#endif

namespace conditions {
	namespace {
		constexpr int32_t slowestSpeed = 40;
		// Keeps the difference between two amounts inside 32 bits.
		constexpr int32_t largestChange = std::numeric_limits<int32_t>::max() / 2;

		// The chance to end a paralysis, by the tier of the imbuement.
		constexpr std::array<int32_t, 4> chanceByTier { 0, 15, 25, 50 };

		// The best values of all the imbuements against paralysis of a player.
		struct Deflection {
			bool inPlayerFights = false;
			int32_t chance = 0;
		};

		int32_t deflectionChance(const Imbuement &imbuement) {
			if (const int32_t ownChance = imbuement.paralysisRemoveChance; ownChance != 0) {
				return ownChance;
			}
			const auto tier = imbuement.getBaseID();
			return tier < chanceByTier.size() ? chanceByTier[tier] : 0;
		}

		Deflection deflectionOf(const Player &player) {
			Deflection best;
			const auto boots = player.getInventoryItem(CONST_SLOT_FEET);
			const uint8_t slots = boots ? boots->getImbuementSlot() : 0;
			for (uint8_t slot = 0; slot < slots; ++slot) {
				ImbuementInfo info;
				const bool isUsed = boots->getImbuementInfo(slot, &info) && info.imbuement;
				if (isUsed && info.imbuement->getCategory() == IMBUEMENT_PARALYSIS_DEFLECTION) {
					best.inPlayerFights |= info.imbuement->pvpParalysisDeflect;
					best.chance = std::max(best.chance, deflectionChance(*info.imbuement));
				}
			}
			return best;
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
		if (m_amount == 0) {
			m_amount = m_formula.roll(context.creature()->getBaseSpeed(), context.type() == CONDITION_PARALYZE);
		}
		if (!context.running()) {
			return;
		}
		const int32_t next = std::clamp(m_amount, -largestChange, largestChange);
		const int32_t difference = next - m_applied.value;
		m_applied.value = next;
		if (difference != 0) {
			g_game().changeSpeed(context.creature(), difference);
		}
	}

	bool SpeedEffect::start(const EffectContext &context) {
		apply(context);
		return true;
	}

	void SpeedEffect::end(const EffectContext &context) {
		if (const int32_t change = m_applied.take(); change != 0) {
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
		m_amount = from.m_amount;
		m_formula = from.m_formula;
		apply(context);
	}
} // namespace conditions
