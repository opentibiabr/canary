/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "game/game.hpp"
#include "game/movement/teleport.hpp"
#include "items/tile.hpp"
#include "lib/logging/in_memory_logger.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <utility>
	#include <vector>
#endif

namespace {
	constexpr uint16_t itemId = 0;
	/// It is always on top of the tile, as the magic forcefield. An item does not enter a tile where the teleport is not.
	constexpr uint16_t teleportId = 1;

	/// Each test puts teleports in a row of tiles. The number of a tile is its place in the row.
	class TeleportTest : public testing::Test {
	protected:
		void SetUp() override {
			m_previousContainer = DI::getTestContainer();
			InMemoryLogger::install(m_injector);
			DI::setTestContainer(&m_injector);
			m_originalSize = Item::items.getItems().size();
			if (m_originalSize <= teleportId) {
				Item::items.getItems().resize(teleportId + 1);
			}
			m_wasMovable = std::exchange(Item::items.getItemType(itemId).movable, true);
			m_topOrder = std::exchange(Item::items.getItemType(teleportId).alwaysOnTopOrder, 2);
			// The map keeps its tiles, so each test has its own row.
			++s_row;
		}

		void TearDown() override {
			for (const auto &teleport : m_teleports) {
				teleport->getTile()->removeThing(teleport, 1);
			}
			for (const auto &item : m_items) {
				item->getTile()->removeThing(item, 1);
			}
			Item::items.getItemType(itemId).movable = m_wasMovable;
			Item::items.getItemType(teleportId).alwaysOnTopOrder = m_topOrder;
			Item::items.getItems().resize(m_originalSize);
			DI::setTestContainer(m_previousContainer);
		}

		static std::shared_ptr<Tile> getTile(uint16_t number) {
			return g_game().map.getOrCreateTile(Position(3000 + number, 3000 + s_row, 7), true);
		}

		std::shared_ptr<Teleport> addTeleport(uint16_t from, uint16_t to) {
			const auto teleport = std::make_shared<Teleport>(teleportId);
			teleport->setDestPos(getTile(to)->getPosition());
			getTile(from)->internalAddThing(teleport);
			EXPECT_EQ(getTile(from)->getTeleportItem(), teleport);
			m_teleports.push_back(teleport);
			return teleport;
		}

		/// An item that can leave this tile, and enter the others that are used by the test.
		std::shared_ptr<Item> addMovableItem(uint16_t number) {
			for (uint16_t i = number; i < number + 3; ++i) {
				getTile(i)->setGround(std::make_shared<Item>(itemId));
			}
			const auto item = std::make_shared<Item>(itemId);
			getTile(number)->internalAddThing(item);
			m_items.push_back(item);
			return item;
		}

		static bool isEndless(const std::shared_ptr<Teleport> &teleport) {
			return teleport->checkInfinityLoop(g_game().map.getTile(teleport->getDestPos()));
		}

	private:
		inline static uint16_t s_row = 0;
		di::extension::injector<> m_injector;
		di::extension::injector<>* m_previousContainer = nullptr;
		size_t m_originalSize = 0;
		bool m_wasMovable = false;
		decltype(ItemType::alwaysOnTopOrder) m_topOrder {};
		std::vector<std::shared_ptr<Item>> m_items;
		std::vector<std::shared_ptr<Teleport>> m_teleports;
	};
}

TEST_F(TeleportTest, ARowOfTeleportsThatEndsIsNotALoop) {
	const auto first = addTeleport(1, 2);
	EXPECT_FALSE(isEndless(first));
	for (uint16_t number = 2; number <= 9; ++number) {
		addTeleport(number, number + 1);
		EXPECT_FALSE(isEndless(first)) << "with " << number << " teleports";
	}
	EXPECT_FALSE(first->checkInfinityLoop(nullptr));
}

TEST_F(TeleportTest, ALoopThatComesBackToTheTeleportIsFound) {
	EXPECT_TRUE(isEndless(addTeleport(1, 1)));

	const auto first = addTeleport(2, 3);
	addTeleport(3, 4);
	EXPECT_FALSE(isEndless(first));
	addTeleport(4, 2);
	EXPECT_TRUE(isEndless(first));
}

TEST_F(TeleportTest, ALoopAheadThatNeverComesBackIsFound) {
	// The teleports before the loop, and the ones in it.
	for (uint16_t before = 1; before <= 4; ++before) {
		for (uint16_t inside = 1; inside <= 5; ++inside) {
			SCOPED_TRACE(testing::Message() << before << " before, " << inside << " inside");
			const auto start = static_cast<uint16_t>(before * 100 + inside * 10);
			const auto first = addTeleport(start, start + 1);
			for (uint16_t i = 1; i < before + inside; ++i) {
				const auto isLast = i == before + inside - 1;
				addTeleport(start + i, start + (isLast ? before : i + 1));
			}
			EXPECT_TRUE(isEndless(first));
		}
	}
}

TEST_F(TeleportTest, AnItemGoesThroughATeleportButStaysOutOfALoop) {
	const auto normal = addTeleport(1, 2);
	const auto movedItem = addMovableItem(1);
	normal->addThing(movedItem);
	EXPECT_EQ(movedItem->getTile(), getTile(2));

	const auto first = addTeleport(4, 5);
	addTeleport(5, 6);
	addTeleport(6, 5);
	const auto item = addMovableItem(4);
	first->addThing(item);
	EXPECT_EQ(item->getTile(), getTile(4));
}
