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
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <memory>
#endif

namespace conditions {
	// The groups of values that a condition can change. Values are applied in this order.
	enum class ModifierGroup : uint8_t {
		Buff,
		Absorb,
		Increase,
		CharmChance,
		Skill,
		Stat,
		// These two change nothing by themselves. Other code asks for them.
		DefenseDisabled,
		ShieldReduction,
	};

	inline constexpr std::array<uint8_t, 8> modifierGroupSizes { BUFF_LAST + 1, COMBAT_COUNT, COMBAT_COUNT, 1, SKILL_LAST + 1, STAT_LAST + 1, 1, 1 };

	[[nodiscard]] constexpr size_t groupSize(ModifierGroup group) {
		return modifierGroupSizes[static_cast<size_t>(group)];
	}

	// One changed value. Only the values that were set exist, because a condition usually changes one or two.
	struct Modifier {
		// The fixed amount, or the amount that was calculated from the percent.
		int32_t amount = 0;
		// 0 means not set.
		int32_t percent = 0;
		// What the creature received, to subtract the same at the end.
		Unshared<int32_t> applied;
		ModifierGroup group = ModifierGroup::Buff;
		uint8_t index = 0;
	};

	struct ModifierEffect {
		static constexpr bool needsCreature = true;
		static constexpr uint8_t maximumShieldReduction = 50;

		bool setParameter(const EffectContext &context, int32_t parameter, int32_t value);
		bool setShieldReduction(uint8_t reduction);
		[[nodiscard]] uint8_t shieldReduction() const {
			return static_cast<uint8_t>(amountOf(ModifierGroup::ShieldReduction, 0));
		}
		[[nodiscard]] bool disablesDefense() const {
			return amountOf(ModifierGroup::DefenseDisabled, 0) != 0;
		}

		bool start(const EffectContext &context);
		void end(const EffectContext &context);
		bool admit(const EffectContext &context, const Condition &other, const ModifierEffect &from);
		void renew(const EffectContext &context, const Condition &other, const ModifierEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			const auto list = [&self, &archive](ConditionAttr_t attribute, ModifierGroup group) {
				archive.template each<int32_t>(
					attribute,
					[&self, group](auto &&write) {
						for (size_t index = 0; index < groupSize(group); ++index) {
							write(self.amountOf(group, index));
						}
					},
					[&self, group](size_t index, auto read) { self.load(group, index, read); }
				);
			};
			const auto damageTypes = [&self, &archive](ConditionAttr_t attribute, ModifierGroup group) {
				archive.template pairs<COMBAT_COUNT>(
					attribute,
					[&self, group](size_t index) { return self.amountOf(group, index); },
					[&self, group](size_t index, auto read) { self.load(group, index, read); }
				);
			};

			list(CONDITIONATTR_SKILLS, ModifierGroup::Skill);
			list(CONDITIONATTR_STATS, ModifierGroup::Stat);
			list(CONDITIONATTR_BUFFS, ModifierGroup::Buff);
			damageTypes(CONDITIONATTR_ABSORBS, ModifierGroup::Absorb);
			damageTypes(CONDITIONATTR_INCREASES, ModifierGroup::Increase);
			archive.template property<int8_t>(CONDITIONATTR_CHARM_CHANCE_MODIFIER, true, self.amountOf(ModifierGroup::CharmChance, 0), [&self](auto read) {
				self.load(ModifierGroup::CharmChance, 0, read);
				return true;
			});
			const uint8_t reduction = self.shieldReduction();
			archive.template property<uint8_t>(CONDITIONATTR_SHIELD_ATTACK_DAMAGE_REDUCTION_BONUS, reduction != 0, reduction, [&self](auto read) {
				return self.setShieldReduction(read);
			});
		}

	private:
		// What changed on the creature.
		struct Changes {
			bool buffs = false;
			bool skillsOrStats = false;
		};

		[[nodiscard]] int32_t amountOf(ModifierGroup group, size_t index) const;
		// Finds the value, or creates it in the order of the groups.
		Modifier &at(ModifierGroup group, size_t index);
		// Keeps a loaded amount. Positions that do not exist are skipped.
		void load(ModifierGroup group, size_t index, int32_t amount);

		void apply(const EffectContext &context);
		bool applyGroup(const EffectContext &context, const std::shared_ptr<Player> &player, ModifierGroup group, size_t &position);
		Changes undo(const EffectContext &context, const std::shared_ptr<Player> &player);
		void announceUndo(const EffectContext &context, const std::shared_ptr<Player> &player, Changes changes) const;

		ShortList<Modifier, 6> m_modifiers;
	};
} // namespace conditions
