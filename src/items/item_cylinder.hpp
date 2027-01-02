/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "items/cylinder.hpp"
#include "items/item.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
#endif

/**
 * An item of the map that does something with what is put on it, and keeps nothing: a teleport, a dustbin or a mailbox.
 * A new one says what it accepts in queryAdd, and what it does in receive.
 */
class ItemCylinder : public Item, public Cylinder {
public:
	explicit ItemCylinder(uint16_t itemId) :
		Item(itemId) { }

	std::shared_ptr<Cylinder> getCylinder() final;

	ReturnValue queryMaxCount(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t amount, uint32_t &maxQueryCount, uint32_t flags) override;
	ReturnValue queryRemove(const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &actor = nullptr) override;
	std::shared_ptr<Cylinder> queryDestination(int32_t &index, const std::shared_ptr<Thing> &thing, std::shared_ptr<Item> &destItem, uint32_t &flags) final;

	void addThing(const std::shared_ptr<Thing> &thing) final;
	void addThing(int32_t index, const std::shared_ptr<Thing> &thing) final;

	// There is never something inside to change or to remove.
	void updateThing(const std::shared_ptr<Thing> &, uint16_t, uint32_t) final { }
	void replaceThing(uint32_t, const std::shared_ptr<Thing> &) final { }
	void removeThing(const std::shared_ptr<Thing> &, uint32_t) final { }

	void postAddNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &oldParent, int32_t index, CylinderLink_t link = LINK_OWNER) final;
	void postRemoveNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &newParent, int32_t index, CylinderLink_t link = LINK_OWNER) final;

private:
	/** What the item does with a thing that was put on it. The thing is never null, and is still in the tile. */
	virtual void receive(const std::shared_ptr<Thing> &thing) = 0;
};
