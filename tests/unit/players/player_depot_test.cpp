#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/players/player.hpp"

TEST(PlayerDepotTest, FailedLockerActivationDoesNotMarkStorageLoaded) {
	auto player = std::make_shared<Player>();

	EXPECT_FALSE(player->hasLoadedDepotStorage());
	EXPECT_EQ(player->activateDepotLocker(1), nullptr);
	EXPECT_FALSE(player->hasLoadedDepotStorage());
	EXPECT_EQ(player->getActiveDepotLocker(), nullptr);
}

TEST(PlayerDepotTest, FailedLockerActivationPreservesLoadedStorageState) {
	auto player = std::make_shared<Player>();
	player->markDepotStorageLoaded();

	EXPECT_EQ(player->activateDepotLocker(1), nullptr);
	EXPECT_TRUE(player->hasLoadedDepotStorage());
	EXPECT_EQ(player->getActiveDepotLocker(), nullptr);
}

TEST(PlayerDepotTest, LoadedDepotIsNotRewrittenUntilAccessed) {
	auto player = std::make_shared<Player>();
	player->markDepotStorageLoaded();

	EXPECT_FALSE(player->shouldSaveDepotStorage());
	EXPECT_EQ(player->getDepotChest(1, false), nullptr);
	EXPECT_TRUE(player->shouldSaveDepotStorage());
}

TEST(PlayerDepotTest, AccessedDepotIsNotSavedWithoutLoadedStorage) {
	auto player = std::make_shared<Player>();

	EXPECT_EQ(player->getDepotChest(1, false), nullptr);
	EXPECT_FALSE(player->shouldSaveDepotStorage());
}

TEST(PlayerDepotTest, LoadingResetsAccessFromChestReconstruction) {
	auto player = std::make_shared<Player>();

	EXPECT_EQ(player->getDepotChest(1, false), nullptr);
	player->markDepotStorageLoaded();
	EXPECT_FALSE(player->shouldSaveDepotStorage());
}
