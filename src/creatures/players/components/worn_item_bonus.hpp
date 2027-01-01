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

class Item;
class ItemType;
class Player;

/// What an item gives to the player who wears it: imbuements, conditions, speed, skills and stats. Each slot gives the bonus of one item at
/// a time, so to give or to take the same bonus twice does nothing.
class WornItemBonus final {
public:
	/// The form is the type that the item had before it changed into the one that is worn. It chooses the conditions and the percentages.
	/// Returns false when the slot already gives a bonus.
	static bool give(Player &player, const std::shared_ptr<Item> &item, Slots_t slot, const ItemType &form);
	/// Returns false when the slot gives no bonus.
	static bool take(Player &player, const std::shared_ptr<Item> &item, Slots_t slot);
};
