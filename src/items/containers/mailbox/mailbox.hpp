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

class Player;

/** Sends a parcel or a letter to the inbox of the player whose name is written on it. */
class Mailbox final : public ItemCylinder {
public:
	using ItemCylinder::ItemCylinder;

	std::shared_ptr<Mailbox> getMailbox() override {
		return static_self_cast<Mailbox>();
	}

	ReturnValue queryAdd(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &actor = nullptr) override;

private:
	void receive(const std::shared_ptr<Thing> &thing) override;
};
