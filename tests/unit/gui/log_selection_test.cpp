/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_buffer.hpp"
#include "gui/log_selection.hpp"

#include <gtest/gtest.h>

namespace {
	gui::LogEntry makeLine(uint64_t id, std::string text) {
		return { .text = std::move(text), .id = id };
	}

	using Range = std::pair<size_t, size_t>;
}

TEST(GuiLogSelectionTest, SelectsAPartOfALineInBothDirections) {
	const auto line = makeLine(5, "Player saved");
	gui::LogSelection selection;
	EXPECT_TRUE(selection.isEmpty());
	EXPECT_FALSE(selection.hasStart());

	selection.start({ 5, 7 });
	EXPECT_TRUE(selection.hasStart());
	EXPECT_TRUE(selection.isEmpty());
	EXPECT_FALSE(selection.contains(line));

	selection.extend({ 5, 12 });
	EXPECT_EQ(Range(7, 12), selection.rangeIn(line));
	selection.extend({ 5, 0 });
	EXPECT_EQ(Range(0, 7), selection.rangeIn(line));
	EXPECT_FALSE(selection.hasWholeLines());
	EXPECT_FALSE(selection.contains(makeLine(4, "other")));

	selection.clear();
	EXPECT_TRUE(selection.isEmpty());
	EXPECT_FALSE(selection.hasStart());
	EXPECT_EQ(Range(0, 0), selection.rangeIn(line));
}

TEST(GuiLogSelectionTest, DoesNotExtendAfterLosingItsStart) {
	gui::LogSelection selection;
	selection.start({ 5, 0 });
	selection.extend({ 6, 2 });
	selection.clear();

	selection.extend({ 9, 4 });
	EXPECT_TRUE(selection.isEmpty());
	EXPECT_FALSE(selection.contains(makeLine(8, "survivor")));
}

TEST(GuiLogSelectionTest, SelectsWholeLinesAcrossSeveralLines) {
	gui::LogSelection selection;
	selection.start({ 7, 3 });
	selection.extend({ 5, 2 });

	EXPECT_TRUE(selection.hasWholeLines());
	EXPECT_EQ(7u, selection.lastLine());
	EXPECT_FALSE(selection.contains(makeLine(4, "before")));
	EXPECT_EQ(Range(0, 5), selection.rangeIn(makeLine(5, "first")));
	EXPECT_TRUE(selection.contains(makeLine(6, "")));
	EXPECT_EQ(Range(0, 4), selection.rangeIn(makeLine(7, "last")));
	EXPECT_FALSE(selection.contains(makeLine(8, "after")));
}

TEST(GuiLogSelectionTest, SelectsTheWordAroundThePosition) {
	const auto line = makeLine(1, "World type set");
	gui::LogSelection selection;
	for (const auto &[offset, expected] : { std::pair { 0, Range(0, 5) }, std::pair { 8, Range(6, 10) }, std::pair { 14, Range(11, 14) }, std::pair { 99, Range(11, 14) } }) {
		selection.selectWord({ 1, static_cast<size_t>(offset) }, line.text);
		EXPECT_EQ(expected, selection.rangeIn(line));
	}

	selection.selectWord({ 1, 0 }, "");
	EXPECT_TRUE(selection.isEmpty());
}
