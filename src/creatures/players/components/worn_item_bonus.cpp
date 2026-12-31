/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/components/worn_item_bonus.hpp"

#include "creatures/conditions/player_conditions.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/item.hpp"

namespace {
	/// The sign of every number of the bonus.
	enum Direction : int8_t {
		Taken = -1,
		Given = 1,
	};

	void changeImbuements(Player &player, const std::shared_ptr<Item> &item, Direction direction) {
		if (direction == Given) {
			g_imbuementDecay().startImbuementDecay(item);
		} else {
			g_imbuementDecay().stopImbuementDecay(item);
		}

		const auto change = direction == Given ? &Player::addItemImbuementStats : &Player::removeItemImbuementStats;
		for (uint8_t imbuementSlot = 0; imbuementSlot < item->getImbuementSlot(); ++imbuementSlot) {
			player.updateImbuementTrackerStats();
			if (ImbuementInfo info; item->getImbuementInfo(imbuementSlot, &info)) {
				(player.*change)(info.imbuement);
			}
		}
	}

	void changeSpeed(Player &player, const ItemType &type, Direction direction) {
		if (const auto speed = type.getSpeed(); speed != 0) {
			g_game().changePlayerSpeed(player.getPlayer(), direction * speed);
		}
	}

	void changeSkills(Player &player, const ItemType &type, Direction direction) {
		for (auto skill = static_cast<int>(SKILL_FIRST); skill <= SKILL_LAST; ++skill) {
			player.setVarSkill(static_cast<skills_t>(skill), direction * type.getSkill(static_cast<skills_t>(skill)));
		}
	}

	/// A change of a stat also tells the clients, so nothing happens for a stat that the item does not have.
	void changeStat(Player &player, const ItemType &type, stats_t stat, Direction direction) {
		if (const auto points = type.getStat(stat); points != 0) {
			player.setVarStats(stat, direction * points);
		}
	}

	/// The percentage counts from what the player has without items: 110 gives one tenth more.
	void changeStatPercentage(Player &player, const Abilities &abilities, stats_t stat, Direction direction) {
		if (const auto percentage = abilities.statsPercent[stat]; percentage != 0) {
			player.setVarStats(stat, direction * static_cast<int32_t>(player.getDefaultStats(stat) * ((percentage - 100) / 100.f)));
		}
	}

	template <typename Change>
	void forEachStat(const Change &change) {
		for (auto stat = static_cast<int>(STAT_FIRST); stat <= STAT_LAST; ++stat) {
			change(static_cast<stats_t>(stat));
		}
	}
}

bool WornItemBonus::give(Player &player, const std::shared_ptr<Item> &item, Slots_t slot, const ItemType &form) {
	if (player.isItemAbilityEnabled(slot)) {
		return false;
	}

	player.setItemAbility(slot, true);
	changeImbuements(player, item, Given);
	if (!form.abilities) {
		return true;
	}

	const auto &type = Item::items[item->getID()];
	const auto &abilities = *form.abilities;
	const auto source = static_cast<ConditionId_t>(slot);
	const PlayerConditions conditions(player);
	conditions.startItemStates(source, abilities);
	changeSpeed(player, type, Given);
	conditions.startItemCare(source, abilities);
	changeSkills(player, type, Given);
	forEachStat([&](stats_t stat) {
		changeStat(player, type, stat, Given);
		changeStatPercentage(player, abilities, stat, Given);
	});
	return true;
}

bool WornItemBonus::take(Player &player, const std::shared_ptr<Item> &item, Slots_t slot) {
	if (!player.isItemAbilityEnabled(slot)) {
		return false;
	}

	player.setItemAbility(slot, false);
	changeImbuements(player, item, Taken);

	const auto &type = Item::items[item->getID()];
	if (!type.abilities) {
		return true;
	}

	const auto &abilities = *type.abilities;
	const PlayerConditions conditions(player);
	conditions.endItemStates(static_cast<ConditionId_t>(slot), abilities);
	forEachStat([&](stats_t stat) { changeStatPercentage(player, abilities, stat, Taken); });
	changeSkills(player, type, Taken);
	forEachStat([&](stats_t stat) { changeStat(player, type, stat, Taken); });
	changeSpeed(player, type, Taken);
	conditions.endItemCare(abilities);
	return true;
}
