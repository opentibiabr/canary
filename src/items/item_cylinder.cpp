/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/item_cylinder.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

std::shared_ptr<Cylinder> ItemCylinder::getCylinder() {
	return static_self_cast<ItemCylinder>();
}

ReturnValue ItemCylinder::queryMaxCount(int32_t, const std::shared_ptr<Thing> &, uint32_t amount, uint32_t &maxQueryCount, uint32_t) {
	maxQueryCount = std::max<uint32_t>(1, amount);
	return RETURNVALUE_NOERROR;
}

ReturnValue ItemCylinder::queryRemove(const std::shared_ptr<Thing> &, uint32_t, uint32_t, const std::shared_ptr<Creature> &) {
	return RETURNVALUE_NOTPOSSIBLE;
}

std::shared_ptr<Cylinder> ItemCylinder::queryDestination(int32_t &, const std::shared_ptr<Thing> &, std::shared_ptr<Item> &, uint32_t &) {
	return getCylinder();
}

void ItemCylinder::addThing(const std::shared_ptr<Thing> &thing) {
	if (thing) {
		receive(thing);
	}
}

void ItemCylinder::addThing(int32_t, const std::shared_ptr<Thing> &thing) {
	addThing(thing);
}

void ItemCylinder::postAddNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &oldParent, int32_t index, CylinderLink_t) {
	getParent()->postAddNotification(thing, oldParent, index, LINK_PARENT);
}

void ItemCylinder::postRemoveNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &newParent, int32_t index, CylinderLink_t) {
	getParent()->postRemoveNotification(thing, newParent, index, LINK_PARENT);
}
