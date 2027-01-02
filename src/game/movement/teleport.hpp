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

class Tile;

class Teleport final : public ItemCylinder {
public:
	using ItemCylinder::ItemCylinder;

	std::shared_ptr<Teleport> getTeleport() override {
		return static_self_cast<Teleport>();
	}

	// serialization
	Attr_ReadValue readAttr(AttrTypes_t attr, PropStream &propStream) override;
	void serializeAttr(PropWriteStream &propWriteStream) const override;

	const Position &getDestPos() const {
		return destPos;
	}
	void setDestPos(Position pos) {
		destPos = pos;
	}

	/// If who goes to this tile would be teleported for ever, through this teleport or only through others.
	bool checkInfinityLoop(const std::shared_ptr<Tile> &destTile);

	// cylinder implementations
	ReturnValue queryAdd(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &actor = nullptr) override;
	ReturnValue queryMaxCount(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t &maxQueryCount, uint32_t flags) override;
	ReturnValue queryRemove(const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &actor = nullptr) override;

private:
	void receive(const std::shared_ptr<Thing> &thing) override;

	Position destPos;
};
