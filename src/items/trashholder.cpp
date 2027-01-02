/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/trashholder.hpp"

#include "game/game.hpp"

ReturnValue TrashHolder::queryAdd(int32_t, const std::shared_ptr<Thing> &thing, uint32_t, uint32_t, const std::shared_ptr<Creature> &actor) {
	const auto item = thing ? thing->getItem() : nullptr;
	return item && item->hasOwner() && !item->isOwner(actor) ? RETURNVALUE_ITEMISNOTYOURS : RETURNVALUE_NOERROR;
}

void TrashHolder::receive(const std::shared_ptr<Thing> &thing) {
	const auto item = thing->getItem();
	if (!item || !canDestroy(item)) {
		return;
	}

	g_game().internalRemoveItem(item);
	if (const auto effect = items[id].magicEffect; effect != CONST_ME_NONE) {
		g_game().addMagicEffect(getPosition(), effect);
	}
}

bool TrashHolder::canDestroy(const std::shared_ptr<Item> &item) {
	if (item.get() == this || !item->hasProperty(CONST_PROP_MOVABLE) || item->isCarpet() || item->getID() == ITEM_DECORATION_KIT) {
		return false;
	}

	// What hangs on a wall is not on the ground.
	if (!item->isHangable() || !items[id].isGroundTile()) {
		return true;
	}
	const auto tile = std::dynamic_pointer_cast<Tile>(getParent());
	return !tile || !tile->hasFlag(TILESTATE_SUPPORTS_HANGABLE);
}
