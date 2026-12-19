/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <initializer_list>
	#include <memory>
	#include <optional>
	#include <string>
	#include <vector>
#endif

#include "creatures/npcs/npc.hpp"
#include "creatures/npcs/npcs.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/items_definitions.hpp"
#include "lib/logging/in_memory_logger.hpp"

// Global item prices (ItemType buy/sell price, read by the supply tracker and by
// ItemType:getBuyPrice) come from the gold shops of NPC types that are in the
// world: not from a type that is only loaded or constructed, and they follow the
// type's shop and currency after the first NPC of the type is placed.
namespace {
	constexpr uint16_t kFirstItemId = 65010;
	constexpr uint16_t kSecondItemId = 65011;
	constexpr uint16_t kTokenCurrencyId = 22721;

	ShopBlock shopBlock(uint16_t itemId, uint32_t buyPrice, uint32_t sellPrice) {
		ShopBlock block;
		block.itemId = itemId;
		block.itemName = "npc global prices test item";
		block.itemBuyPrice = buyPrice;
		block.itemSellPrice = sellPrice;
		return block;
	}

	std::shared_ptr<NpcType> shopType(const std::string &name, uint16_t currencyId, std::initializer_list<ShopBlock> blocks) {
		auto npcType = std::make_shared<NpcType>(name);
		npcType->name = name;
		npcType->nameDescription = name;
		npcType->info.currencyId = currencyId;
		for (const auto &block : blocks) {
			npcType->loadShop(npcType, block);
		}
		return npcType;
	}

	class NpcGlobalPricesTest : public ::testing::Test {
	protected:
		static void SetUpTestSuite() {
			previousTestContainer = DI::getTestContainer();
			injector = std::make_unique<di::extension::injector<>>();
			InMemoryLogger::install(*injector);
			DI::setTestContainer(injector.get());

			auto &items = Item::items.getItems();
			originalItemsSize = items.size();
			if (kFirstItemId < originalItemsSize) {
				originalFirstItem.emplace(std::move(items[kFirstItemId]));
			}
			if (kSecondItemId < originalItemsSize) {
				originalSecondItem.emplace(std::move(items[kSecondItemId]));
			}
			if (items.size() <= kSecondItemId) {
				items.resize(kSecondItemId + 1);
			}
		}

		static void TearDownTestSuite() {
			auto &items = Item::items.getItems();
			if (originalFirstItem && kFirstItemId < items.size()) {
				items[kFirstItemId] = std::move(*originalFirstItem);
			}
			if (originalSecondItem && kSecondItemId < items.size()) {
				items[kSecondItemId] = std::move(*originalSecondItem);
			}
			if (items.size() > originalItemsSize) {
				items.resize(originalItemsSize);
			}
			DI::setTestContainer(previousTestContainer);
			injector.reset();
		}

		void SetUp() override {
			auto &items = Item::items.getItems();
			for (const auto id : { kFirstItemId, kSecondItemId }) {
				items[id] = ItemType {};
				items[id].id = id;
			}
		}

		void TearDown() override {
			for (const auto &npc : placed) {
				g_game().removeCreature(npc, false);
			}
			placed.clear();
		}

		// Places the NPC through Game::internalPlaceCreature without a creature
		// check, the path of the startup spawn (SpawnNpc::spawnNpc, which also asks
		// for an extended position; the test tile is free, so that changes nothing)
		// and the first step of every runtime placement (Game::placeCreature).
		std::shared_ptr<Npc> placedNpc(const std::shared_ptr<NpcType> &npcType) {
			static uint16_t nextX = 1000;
			const Position position { nextX++, 1000, 7 };
			g_game().map.getOrCreateTile(position, true);
			auto npc = std::make_shared<Npc>(npcType);
			EXPECT_TRUE(g_game().internalPlaceCreature(npc, position, false, true));
			placed.push_back(npc);
			return npc;
		}

		static const ItemType &itemType(uint16_t id) {
			return Item::items.getItemType(id);
		}

		std::vector<std::shared_ptr<Npc>> placed;

		inline static std::unique_ptr<di::extension::injector<>> injector;
		inline static di::extension::injector<>* previousTestContainer = nullptr;
		inline static size_t originalItemsSize = 0;
		inline static std::optional<ItemType> originalFirstItem;
		inline static std::optional<ItemType> originalSecondItem;
	};
}

TEST_F(NpcGlobalPricesTest, ConstructingAnNpcThatIsNeverPlacedSetsNoPrice) {
	const auto npcType = shopType("NpcGlobalPricesNeverPlaced", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });

	const auto npc = std::make_shared<Npc>(npcType);

	EXPECT_EQ(0u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(0u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(0u, itemType(kFirstItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, NpcWhosePlacementFailsSetsNoPrice) {
	const auto npcType = shopType("NpcGlobalPricesFailedPlacement", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = std::make_shared<Npc>(npcType);

	// no tile at this position: the placement fails, as for an NPC spawned at an
	// invalid spot
	EXPECT_FALSE(g_game().internalPlaceCreature(npc, Position { 60000, 60000, 15 }, false, true));

	EXPECT_EQ(0u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(0u, itemType(kFirstItemId).lowestBuyPrice);
}

TEST_F(NpcGlobalPricesTest, PlacingAGoldShopNpcSetsHighestAndLowestPrices) {
	const auto cheap = shopType("NpcGlobalPricesCheap", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 80, 30) });
	const auto dear = shopType("NpcGlobalPricesDear", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 120, 50) });

	const auto first = placedNpc(cheap);
	const auto second = placedNpc(dear);

	EXPECT_EQ(120u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(80u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(50u, itemType(kFirstItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, PlacingATokenShopNpcSetsNoGoldPrice) {
	const auto npcType = shopType("NpcGlobalPricesTokens", kTokenCurrencyId, { shopBlock(kFirstItemId, 5, 0) });

	const auto npc = placedNpc(npcType);

	EXPECT_EQ(0u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(0u, itemType(kFirstItemId).lowestBuyPrice);
}

TEST_F(NpcGlobalPricesTest, SwitchingAPlacedTypeToGoldRegistersItsPrices) {
	const auto npcType = shopType("NpcGlobalPricesSwitch", kTokenCurrencyId, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = placedNpc(npcType);

	npc->setCurrency(ITEM_GOLD_COIN);

	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(100u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(40u, itemType(kFirstItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, ShopItemAddedToAPlacedTypeIsRegistered) {
	const auto npcType = shopType("NpcGlobalPricesReload", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = placedNpc(npcType);

	npcType->loadShop(npcType, shopBlock(kSecondItemId, 70, 20));

	EXPECT_EQ(70u, itemType(kSecondItemId).buyPrice);
	EXPECT_EQ(70u, itemType(kSecondItemId).lowestBuyPrice);
	EXPECT_EQ(20u, itemType(kSecondItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, ReloadingItemsGetsThePricesBackFromTheNpcsInTheWorld) {
	const auto npcType = shopType("NpcGlobalPricesItemsReload", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = placedNpc(npcType);

	// what Items::reload does to every ItemType
	auto &items = Item::items.getItems();
	items[kFirstItemId] = ItemType {};
	items[kFirstItemId].id = kFirstItemId;
	g_game().registerNpcGlobalPrices();

	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(100u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(40u, itemType(kFirstItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, ReloadingItemsKeepsThePricesOfAPlacedTypeWithNoNpcLeft) {
	// A type from the registry, as the datapack loads them, whose last NPC has
	// left the world: it keeps what it registered, and a reload of items must
	// not take that away.
	const auto npcType = g_npcs().getNpcType("NpcGlobalPricesGone", true);
	npcType->name = "NpcGlobalPricesGone";
	npcType->nameDescription = "NpcGlobalPricesGone";
	npcType->info.currencyId = ITEM_GOLD_COIN;
	npcType->loadShop(npcType, shopBlock(kFirstItemId, 100, 40));
	const auto npc = placedNpc(npcType);
	g_game().removeCreature(npc, false);
	std::erase(placed, npc);
	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);

	auto &items = Item::items.getItems();
	items[kFirstItemId] = ItemType {};
	items[kFirstItemId].id = kFirstItemId;
	g_game().registerNpcGlobalPrices();

	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(100u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(40u, itemType(kFirstItemId).sellPrice);

	// The registry lives for the whole suite: leave nothing that a later
	// registerNpcGlobalPrices() would pick up.
	npcType->info.shopItemVector.clear();
	npcType->placedInWorld = false;
}

// The limits, written down: registration never undoes a price.
TEST_F(NpcGlobalPricesTest, ACheaperBlockAddedLaterDoesNotLowerTheHighestPrice) {
	const auto npcType = shopType("NpcGlobalPricesCheaperLater", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = placedNpc(npcType);

	npcType->loadShop(npcType, shopBlock(kFirstItemId, 80, 30));

	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);
	EXPECT_EQ(80u, itemType(kFirstItemId).lowestBuyPrice);
	EXPECT_EQ(40u, itemType(kFirstItemId).sellPrice);
}

TEST_F(NpcGlobalPricesTest, SwitchingAPlacedTypeAwayFromGoldKeepsItsGoldPrices) {
	const auto npcType = shopType("NpcGlobalPricesAwayFromGold", ITEM_GOLD_COIN, { shopBlock(kFirstItemId, 100, 40) });
	const auto npc = placedNpc(npcType);

	npc->setCurrency(kTokenCurrencyId);

	EXPECT_EQ(100u, itemType(kFirstItemId).buyPrice);
}
