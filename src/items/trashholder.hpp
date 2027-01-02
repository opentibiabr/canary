/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "items/item_cylinder.hpp"

/** Destroys what is put on it, such as a dustbin or the lava. */
class TrashHolder final : public ItemCylinder {
public:
	using ItemCylinder::ItemCylinder;

	std::shared_ptr<TrashHolder> getTrashHolder() override {
		return static_self_cast<TrashHolder>();
	}

	ReturnValue queryAdd(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &actor = nullptr) override;

private:
	void receive(const std::shared_ptr<Thing> &thing) override;

	/** What is movable can still be something that must stay in the tile. */
	bool canDestroy(const std::shared_ptr<Item> &item);
};
