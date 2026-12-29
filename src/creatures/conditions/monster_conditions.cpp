/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/monster_conditions.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/monsters/monsters.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cstdlib>
#endif

namespace conditions {
	namespace {
		struct StateRow {
			std::string_view spellName;
			ConditionType_t type;
			// In milliseconds, when the spell does not say it.
			int32_t duration;
			bool aggressive;
		};

		constexpr std::array stateRows {
			StateRow { "speed", CONDITION_HASTE, 10000, false },
			StateRow { "outfit", CONDITION_OUTFIT, 10000, false },
			StateRow { "invisible", CONDITION_INVISIBLE, 10000, false },
			StateRow { "drunk", CONDITION_DRUNK, 10000, true },
			StateRow { "fear", CONDITION_FEARED, 6000, true },
			StateRow { "soulwars fear", CONDITION_FEARED, 6000, true },
		};

		// The change is in thousandths of the speed, and nobody can lose more than all of it.
		void setSpeed(Condition &condition, int32_t change) {
			constexpr float bonus = 40;
			const float factor = 1.0f + static_cast<float>(std::max(change, -1000)) / 1000.0f;
			condition.setSpeedFormula(factor / 2, bonus, factor, bonus);
		}

		// Returns false when the spell has no look.
		bool setLook(Condition &condition, const MonsterSpell &spell) {
			if (!spell.outfitMonster.empty()) {
				condition.setMonsterLook(spell.outfitMonster);
				return true;
			}
			Outfit_t look;
			look.lookTypeEx = spell.outfitItem;
			return spell.outfitItem != 0 && condition.setLook(look);
		}
	}

	std::optional<MonsterState> createMonsterState(std::string_view spellName, const MonsterSpell &spell) {
		const auto row = std::ranges::find(stateRows, spellName, &StateRow::spellName);
		if (row == stateRows.end()) {
			return std::nullopt;
		}

		const bool slows = row->type == CONDITION_HASTE && spell.speedChange <= 0;
		const auto type = slows ? CONDITION_PARALYZE : row->type;
		MonsterState state;
		state.aggressive = row->aggressive || slows;
		state.condition = Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = spell.duration != 0 ? spell.duration : row->duration });
		if (row->type == CONDITION_HASTE) {
			setSpeed(*state.condition, spell.speedChange);
		} else if (type == CONDITION_OUTFIT && !setLook(*state.condition, spell)) {
			state.condition.reset();
		}
		return state;
	}

	std::shared_ptr<Condition> createMonsterDamage(const MonsterSpell &spell) {
		DamageRange range;
		range.minimum = std::abs(spell.conditionMinDamage);
		range.maximum = spell.conditionMaxDamage != 0 ? std::abs(spell.conditionMaxDamage) : range.minimum;
		// A first hit above the minimum is a mistake, and then the total chooses it.
		if (const int32_t firstHit = std::abs(spell.conditionStartDamage); firstHit <= range.minimum) {
			range.firstHit = firstHit;
		}
		range.interval = spell.tickInterval > 0 ? spell.tickInterval : 2000;
		return Condition::createDamage(spell.conditionType, CONDITIONID_COMBAT, range);
	}
} // namespace conditions
