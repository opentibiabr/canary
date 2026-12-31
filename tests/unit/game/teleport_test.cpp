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

namespace {
	/// Each test puts teleports in a row of tiles. The number of a tile is its place in the row.
	class TeleportTest : public testing::Test {
	protected:
		void SetUp() override {
			m_previousContainer = DI::getTestContainer();
			InMemoryLogger::install(m_injector);
			DI::setTestContainer(&m_injector);
			m_originalSize = Item::items.getItems().size();
			if (m_originalSize == 0) {
				Item::items.getItems().resize(1);
			}
			// The map keeps its tiles, so each test has its own row.
			++s_row;
		}

		void TearDown() override {
			for (const auto &teleport : m_teleports) {
				teleport->getTile()->removeThing(teleport, 1);
			}
			Item::items.getItems().resize(m_originalSize);
			DI::setTestContainer(m_previousContainer);
		}

		static std::shared_ptr<Tile> getTile(uint16_t number) {
			return g_game().map.getOrCreateTile(Position(3000 + number, 3000 + s_row, 7), true);
		}

		std::shared_ptr<Teleport> addTeleport(uint16_t from, uint16_t to) {
			const auto teleport = std::make_shared<Teleport>(0);
			teleport->setDestPos(getTile(to)->getPosition());
			getTile(from)->internalAddThing(teleport);
			EXPECT_EQ(getTile(from)->getTeleportItem(), teleport);
			m_teleports.push_back(teleport);
			return teleport;
		}

		static bool isEndless(const std::shared_ptr<Teleport> &teleport) {
			return teleport->checkInfinityLoop(g_game().map.getTile(teleport->getDestPos()));
		}

	private:
		inline static uint16_t s_row = 0;
		di::extension::injector<> m_injector;
		di::extension::injector<>* m_previousContainer = nullptr;
		size_t m_originalSize = 0;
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

TEST_F(TeleportTest, AnItemStaysOutOfALoop) {
	const auto first = addTeleport(1, 2);
	addTeleport(2, 3);
	addTeleport(3, 2);

	const auto item = std::make_shared<Item>(0);
	getTile(1)->internalAddThing(item);
	first->addThing(item);
	EXPECT_EQ(item->getTile(), getTile(1));
	getTile(1)->removeThing(item, 1);
}
