/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/appearance/mounts/mounts.hpp"
#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"
#include "utils/const.hpp"

class CosmeticOwnershipTest : public ::testing::Test {
private:
	InjectionFixture fixture_ {};
};

TEST_F(CosmeticOwnershipTest, OutfitNeedsEveryRequestedAddon) {
	const auto player = std::make_shared<Player>();
	EXPECT_FALSE(player->hasOwnedOutfit(1675, 0));

	player->addOutfit(1675, 1);
	EXPECT_TRUE(player->hasOwnedOutfit(1675, 0));
	EXPECT_TRUE(player->hasOwnedOutfit(1675, 1));
	EXPECT_FALSE(player->hasOwnedOutfit(1675, 2));
	EXPECT_FALSE(player->hasOwnedOutfit(1675, 3));
	EXPECT_FALSE(player->hasOwnedOutfit(1676, 0));

	player->addOutfit(1675, 2);
	EXPECT_TRUE(player->hasOwnedOutfit(1675, 3));

	player->removeOutfit(1675);
	EXPECT_FALSE(player->hasOwnedOutfit(1675, 0));
}

TEST_F(CosmeticOwnershipTest, MountOwnershipReadsOnlyItsOwnBit) {
	const auto player = std::make_shared<Player>();
	const auto createMount = [](uint8_t id) {
		return std::make_shared<Mount>(id, 1677, "Test Mount", 10, true, "store");
	};
	EXPECT_FALSE(player->hasOwnedMount(createMount(216)));

	// Every storage value holds 31 mounts, so mounts 32 and 62 share the second one.
	player->addStorageValue(PSTRG_MOUNTS_RANGE_START + 1, (1 << 0) | (1 << 30), true);
	EXPECT_TRUE(player->hasOwnedMount(createMount(32)));
	EXPECT_TRUE(player->hasOwnedMount(createMount(62)));
	EXPECT_FALSE(player->hasOwnedMount(createMount(33)));
	EXPECT_FALSE(player->hasOwnedMount(createMount(31)));
	EXPECT_FALSE(player->hasOwnedMount(createMount(63)));
}
