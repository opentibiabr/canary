/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/modifier_effect.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_set.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "lib/logging/logger.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
#endif

namespace conditions {
	namespace {
		using enum ModifierGroup;

		enum class Amount : uint8_t {
			None,
			Fixed,
			Percent,
			// A percent that cannot be negative.
			PositivePercent,
			Flag,
		};

		// Which values a parameter of a script sets.
		struct ParameterRule {
			ModifierGroup group = Buff;
			uint8_t first = 0;
			uint8_t count = 0;
			Amount amount = Amount::None;
		};

		consteval std::array<ParameterRule, 128> makeParameterRules() {
			std::array<ParameterRule, 128> rules {};
			const auto set = [&rules](ConditionParam_t parameter, ModifierGroup group, int first, Amount amount, int count = 1) {
				rules[static_cast<size_t>(parameter)] = { group, static_cast<uint8_t>(first), static_cast<uint8_t>(count), amount };
			};

			set(CONDITION_PARAM_SKILL_MELEE, Skill, SKILL_CLUB, Amount::Fixed, 3);
			set(CONDITION_PARAM_SKILL_FIST, Skill, SKILL_FIST, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_CLUB, Skill, SKILL_CLUB, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_SWORD, Skill, SKILL_SWORD, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_AXE, Skill, SKILL_AXE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_DISTANCE, Skill, SKILL_DISTANCE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_SHIELD, Skill, SKILL_SHIELD, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_FISHING, Skill, SKILL_FISHING, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_CRITICAL_HIT_CHANCE, Skill, SKILL_CRITICAL_HIT_CHANCE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_CRITICAL_HIT_DAMAGE, Skill, SKILL_CRITICAL_HIT_DAMAGE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_LIFE_LEECH_CHANCE, Skill, SKILL_LIFE_LEECH_CHANCE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_LIFE_LEECH_AMOUNT, Skill, SKILL_LIFE_LEECH_AMOUNT, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_MANA_LEECH_CHANCE, Skill, SKILL_MANA_LEECH_CHANCE, Amount::Fixed);
			set(CONDITION_PARAM_SKILL_MANA_LEECH_AMOUNT, Skill, SKILL_MANA_LEECH_AMOUNT, Amount::Fixed);

			set(CONDITION_PARAM_SKILL_MELEEPERCENT, Skill, SKILL_CLUB, Amount::Percent, 3);
			set(CONDITION_PARAM_SKILL_FISTPERCENT, Skill, SKILL_FIST, Amount::Percent);
			set(CONDITION_PARAM_SKILL_CLUBPERCENT, Skill, SKILL_CLUB, Amount::Percent);
			set(CONDITION_PARAM_SKILL_SWORDPERCENT, Skill, SKILL_SWORD, Amount::Percent);
			set(CONDITION_PARAM_SKILL_AXEPERCENT, Skill, SKILL_AXE, Amount::Percent);
			set(CONDITION_PARAM_SKILL_DISTANCEPERCENT, Skill, SKILL_DISTANCE, Amount::Percent);
			set(CONDITION_PARAM_SKILL_SHIELDPERCENT, Skill, SKILL_SHIELD, Amount::Percent);
			set(CONDITION_PARAM_SKILL_FISHINGPERCENT, Skill, SKILL_FISHING, Amount::Percent);

			set(CONDITION_PARAM_STAT_MAXHITPOINTS, Stat, STAT_MAXHITPOINTS, Amount::Fixed);
			set(CONDITION_PARAM_STAT_MAXMANAPOINTS, Stat, STAT_MAXMANAPOINTS, Amount::Fixed);
			set(CONDITION_PARAM_STAT_MAGICPOINTS, Stat, STAT_MAGICPOINTS, Amount::Fixed);
			set(CONDITION_PARAM_STAT_MAXHITPOINTSPERCENT, Stat, STAT_MAXHITPOINTS, Amount::PositivePercent);
			set(CONDITION_PARAM_STAT_MAXMANAPOINTSPERCENT, Stat, STAT_MAXMANAPOINTS, Amount::PositivePercent);
			set(CONDITION_PARAM_STAT_MAGICPOINTSPERCENT, Stat, STAT_MAGICPOINTS, Amount::PositivePercent);
			set(CONDITION_PARAM_STAT_CAPACITYPERCENT, Stat, STAT_CAPACITY, Amount::PositivePercent);

			set(CONDITION_PARAM_BUFF_DAMAGEDEALT, Buff, BUFF_DAMAGEDEALT, Amount::PositivePercent);
			set(CONDITION_PARAM_BUFF_DAMAGERECEIVED, Buff, BUFF_DAMAGERECEIVED, Amount::PositivePercent);
			set(CONDITION_PARAM_BUFF_HEALINGRECEIVED, Buff, BUFF_HEALINGRECEIVED, Amount::PositivePercent);
			set(CONDITION_PARAM_BUFF_HEALINGDEALT, Buff, BUFF_HEALINGDEALT, Amount::PositivePercent);
			set(CONDITION_PARAM_BUFF_HARMONYBONUS, Buff, BUFF_HARMONYBONUS, Amount::PositivePercent);
			set(CONDITION_PARAM_BUFF_AUTOATTACKDEALT, Buff, BUFF_AUTOATTACKDEALT, Amount::PositivePercent);

			set(CONDITION_PARAM_ABSORB_PHYSICALPERCENT, Absorb, COMBAT_PHYSICALDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_FIREPERCENT, Absorb, COMBAT_FIREDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_ENERGYPERCENT, Absorb, COMBAT_ENERGYDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_ICEPERCENT, Absorb, COMBAT_ICEDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_EARTHPERCENT, Absorb, COMBAT_EARTHDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_DEATHPERCENT, Absorb, COMBAT_DEATHDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_HOLYPERCENT, Absorb, COMBAT_HOLYDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_LIFEDRAINPERCENT, Absorb, COMBAT_LIFEDRAIN, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_MANADRAINPERCENT, Absorb, COMBAT_MANADRAIN, Amount::Percent);
			set(CONDITION_PARAM_ABSORB_DROWNPERCENT, Absorb, COMBAT_DROWNDAMAGE, Amount::Percent);

			set(CONDITION_PARAM_INCREASE_PHYSICALPERCENT, Increase, COMBAT_PHYSICALDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_FIREPERCENT, Increase, COMBAT_FIREDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_ENERGYPERCENT, Increase, COMBAT_ENERGYDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_ICEPERCENT, Increase, COMBAT_ICEDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_EARTHPERCENT, Increase, COMBAT_EARTHDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_DEATHPERCENT, Increase, COMBAT_DEATHDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_HOLYPERCENT, Increase, COMBAT_HOLYDAMAGE, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_LIFEDRAINPERCENT, Increase, COMBAT_LIFEDRAIN, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_MANADRAINPERCENT, Increase, COMBAT_MANADRAIN, Amount::Percent);
			set(CONDITION_PARAM_INCREASE_DROWNPERCENT, Increase, COMBAT_DROWNDAMAGE, Amount::Percent);

			set(CONDITION_PARAM_CHARM_CHANCE_MODIFIER, CharmChance, 0, Amount::Fixed);
			set(CONDITION_PARAM_DISABLE_DEFENSE, DefenseDisabled, 0, Amount::Flag);
			return rules;
		}

		constexpr auto parameterRules = makeParameterRules();

		// base * (percent - 100) / 100 in 32-bit floating point, in this exact order of operations.
		int32_t shareAbove(int64_t base, int32_t percent) {
			const float factor = static_cast<float>(static_cast<int64_t>(percent) - 100) / 100.f;
			const float product = static_cast<float>(base) * factor;
			return truncateToInt(product);
		}

		int32_t shareOf(int64_t base, int32_t percent) {
			const float factor = static_cast<float>(percent) / 100.f;
			const float product = static_cast<float>(base) * factor;
			return truncateToInt(product);
		}

		// The part of what is missing to 100.
		int32_t shareOfRest(int32_t current, int32_t percent) {
			return saturate<int32_t>(divideRounded((int64_t { 100 } - current) * percent, 100));
		}

		int32_t amountFromPercent(Creature &creature, const std::shared_ptr<Player> &player, const Modifier &modifier) {
			const int32_t percent = modifier.percent;
			switch (modifier.group) {
				case Buff:
					return shareAbove(creature.getBuff(modifier.index), percent);
				case Absorb:
					return shareOfRest(creature.getAbsorbPercent(indexToCombatType(modifier.index)), percent);
				case Increase:
					return shareOfRest(creature.getIncreasePercent(indexToCombatType(modifier.index)), percent);
				case Skill:
					return player ? shareAbove(player->getBaseSkill(modifier.index), percent) : 0;
				case Stat:
					if (!player) {
						return 0;
					}
					switch (modifier.index) {
						case STAT_MAXHITPOINTS:
							return shareAbove(player->getMaxHealth(), percent);
						case STAT_MAXMANAPOINTS:
							return shareAbove(player->getMaxMana(), percent);
						case STAT_MAGICPOINTS:
							return shareAbove(player->getBaseMagicLevel(), percent);
						case STAT_CAPACITY:
							return shareOf(player->getCapacity(), percent);
						default:
							return 0;
					}
				default:
					return 0;
			}
		}

		void change(Creature &creature, const std::shared_ptr<Player> &player, ModifierGroup group, uint8_t index, int32_t amount) {
			switch (group) {
				case Buff:
					creature.setBuff(static_cast<buffs_t>(index), amount);
					break;
				case Absorb:
					creature.setAbsorbPercent(indexToCombatType(index), amount);
					break;
				case Increase:
					creature.setIncreasePercent(indexToCombatType(index), amount);
					break;
				case CharmChance:
					creature.setCharmChanceModifier(static_cast<int8_t>(creature.getCharmChanceModifier() + amount));
					break;
				case Skill:
					if (player) {
						player->setVarSkill(static_cast<skills_t>(index), amount);
					}
					break;
				case Stat:
					if (player) {
						player->setVarStats(static_cast<stats_t>(index), amount);
					}
					break;
				default:
					break;
			}
		}

		void updateMonsterIcon(const std::shared_ptr<Creature> &creature) {
			if (creature->getMonster()) {
				g_game().updateCreatureIcon(creature);
			}
		}
	}

	int32_t ModifierEffect::amountOf(ModifierGroup group, size_t index) const {
		const auto* found = std::ranges::find_if(m_modifiers, [group, index](const Modifier &modifier) {
			return modifier.group == group && modifier.index == index;
		});
		return found != m_modifiers.end() ? found->amount : 0;
	}

	Modifier &ModifierEffect::at(ModifierGroup group, size_t index) {
		// The list is short, and most values are set in order, so the search starts at the end.
		auto* position = m_modifiers.end();
		for (; position != m_modifiers.begin(); --position) {
			const Modifier &previous = position[-1];
			if (previous.group == group && previous.index == index) {
				return position[-1];
			}
			if (previous.group < group || (previous.group == group && previous.index < index)) {
				break;
			}
		}
		Modifier modifier;
		modifier.group = group;
		modifier.index = static_cast<uint8_t>(index);
		return m_modifiers.insert(position, std::move(modifier));
	}

	void ModifierEffect::load(ModifierGroup group, size_t index, int32_t amount) {
		if (index >= groupSize(group)) {
			g_logger().error("[{}] skipped the saved value {} of the group {}, position {}", __FUNCTION__, amount, static_cast<int>(group), index);
			return;
		}
		if (amount == 0 && amountOf(group, index) == 0) {
			return;
		}
		at(group, index).amount = amount;
	}

	bool ModifierEffect::setParameter(const EffectContext &, int32_t parameter, int32_t value) {
		if (parameter < 0 || static_cast<size_t>(parameter) >= parameterRules.size()) {
			return false;
		}
		const ParameterRule &rule = parameterRules[static_cast<size_t>(parameter)];
		for (size_t index = rule.first; index < size_t { rule.first } + rule.count; ++index) {
			Modifier &modifier = at(rule.group, index);
			switch (rule.amount) {
				case Amount::Fixed:
					modifier.amount = rule.group == CharmChance ? static_cast<int8_t>(value) : value;
					break;
				case Amount::Percent:
					modifier.percent = value;
					break;
				case Amount::PositivePercent:
					modifier.percent = std::max(value, 0);
					break;
				case Amount::Flag:
					modifier.amount = value != 0 ? 1 : 0;
					break;
				case Amount::None:
					break;
			}
		}
		return rule.amount != Amount::None;
	}

	bool ModifierEffect::setShieldReduction(uint8_t reduction) {
		if (reduction > maximumShieldReduction) {
			return false;
		}
		if (reduction != 0 || shieldReduction() != 0) {
			at(ShieldReduction, 0).amount = reduction;
		}
		return true;
	}

	bool ModifierEffect::applyGroup(const EffectContext &context, const std::shared_ptr<Player> &player, ModifierGroup group, size_t &position) {
		Creature &creature = *context.creature();
		bool changed = false;
		// The list is read by position, and the server is called last: it can come back to this condition.
		for (; position < m_modifiers.size() && m_modifiers[position].group <= group && context.running(); ++position) {
			Modifier &modifier = m_modifiers[position];
			if (modifier.group != group || modifier.applied.value != 0) {
				continue;
			}
			if (modifier.percent != 0) {
				modifier.amount = amountFromPercent(creature, player, modifier);
			}
			const int32_t amount = std::max(modifier.amount, -std::numeric_limits<int32_t>::max());
			if (amount != 0) {
				modifier.applied.value = amount;
				changed = true;
				change(creature, player, group, modifier.index, amount);
			}
		}
		return changed;
	}

	void ModifierEffect::apply(const EffectContext &context) {
		const auto player = context.player();
		// The values are in the order of the groups, so one pass over them is enough.
		size_t position = 0;
		if (applyGroup(context, player, Buff, position)) {
			updateMonsterIcon(context.creature());
		}
		applyGroup(context, player, Absorb, position);
		applyGroup(context, player, Increase, position);
		applyGroup(context, player, CharmChance, position);
		if (!player) {
			return;
		}
		if (applyGroup(context, player, Skill, position)) {
			player->sendSkills();
		}
		if (applyGroup(context, player, Stat, position)) {
			player->sendStats();
			player->sendSkills();
		}
	}

	ModifierEffect::Changes ModifierEffect::undo(const EffectContext &context, const std::shared_ptr<Player> &player) {
		Changes changes;
		for (size_t position = 0; position < m_modifiers.size(); ++position) {
			Modifier &modifier = m_modifiers[position];
			const int32_t amount = modifier.applied.take();
			if (amount == 0) {
				// A small percent of a skill can round to 0, and the player is still told.
				changes.skillsOrStats = changes.skillsOrStats || (modifier.group == Skill && modifier.percent != 0);
				continue;
			}
			changes.buffs = changes.buffs || modifier.group == Buff;
			changes.skillsOrStats = changes.skillsOrStats || modifier.group == Skill || modifier.group == Stat;
			change(*context.creature(), player, modifier.group, modifier.index, -amount);
		}
		return changes;
	}

	void ModifierEffect::announceUndo(const EffectContext &context, const std::shared_ptr<Player> &player, Changes changes) const {
		if (changes.buffs) {
			updateMonsterIcon(context.creature());
		}
		if (changes.skillsOrStats && player) {
			player->sendStats();
			player->sendSkills();
		}
	}

	bool ModifierEffect::start(const EffectContext &context) {
		apply(context);
		return true;
	}

	void ModifierEffect::end(const EffectContext &context) {
		const auto player = context.player();
		Changes changes = undo(context, player);
		const uint32_t subId = context.subId();
		if (subId == static_cast<uint32_t>(AttrSubId_t::ExposedWeakness) || subId == static_cast<uint32_t>(AttrSubId_t::SappedStrength)) {
			changes.buffs = changes.buffs || !context.set() || !context.set()->has(*context.creature(), CONDITION_ATTRIBUTES, subId);
		}
		announceUndo(context, player, changes);
	}

	bool ModifierEffect::admit(const EffectContext &context, const Condition &, const ModifierEffect &) {
		if (const uint8_t stage = context.drainBodyStage(); stage > 0) {
			context.creature()->setWheelOfDestinyDrainBodyDebuff(stage);
		}
		return true;
	}

	void ModifierEffect::renew(const EffectContext &context, const Condition &, const ModifierEffect &from) {
		const auto player = context.player();
		const Changes changes = undo(context, player);
		m_modifiers = from.m_modifiers;
		announceUndo(context, player, changes);
		apply(context);
	}
} // namespace conditions
