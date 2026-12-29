/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/server_snapshot.hpp"

#include <gtest/gtest.h>

TEST(GuiSnapshotBoardTest, StartsWithAnEmptySnapshotInTheStartingState) {
	const gui::SnapshotBoard board;

	const auto snapshot = board.latest();
	ASSERT_NE(nullptr, snapshot);
	EXPECT_EQ(gui::ServerStatus::Starting, snapshot->status);
	EXPECT_TRUE(snapshot->playerRows.empty());
}

TEST(GuiSnapshotBoardTest, ReaderKeepsItsSnapshotAfterANewerOneIsPublished) {
	gui::SnapshotBoard board;
	board.publish({ .status = gui::ServerStatus::Online, .players = 1, .playerRows = { { .name = "First" } } });
	const auto first = board.latest();
	board.publish({ .status = gui::ServerStatus::Closed });

	EXPECT_EQ(gui::ServerStatus::Online, first->status);
	ASSERT_EQ(1u, first->playerRows.size());
	EXPECT_EQ("First", first->playerRows[0].name);
	EXPECT_EQ(gui::ServerStatus::Closed, board.latest()->status);
}

TEST(GuiFormatUptimeTest, ShowsDaysOnlyWhenThereAreAny) {
	EXPECT_EQ("00:00:00", gui::formatUptime(0));
	EXPECT_EQ("23:59:59", gui::formatUptime(86399));
	EXPECT_EQ("1d 00:00:00", gui::formatUptime(86400));
	EXPECT_EQ("12d 03:04:05", gui::formatUptime(12 * 86400 + 3 * 3600 + 4 * 60 + 5));
}
