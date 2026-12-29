/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_buffer.hpp"

#include <gtest/gtest.h>

#include <thread>

namespace {
	gui::LogEntry makeEntry(std::string text, gui::LogLevel level = gui::LogLevel::Info) {
		return { std::chrono::system_clock::time_point {}, level, std::move(text) };
	}

	gui::LogBuffer::Batch makeBatch(std::initializer_list<gui::LogEntry> entries, size_t dropped = 0) {
		return { std::deque<gui::LogEntry>(entries), dropped };
	}

	std::vector<std::string> visibleTexts(const gui::LogHistory &history) {
		std::vector<std::string> texts;
		for (const auto* entry : history.visible()) {
			texts.emplace_back(entry->text);
		}
		return texts;
	}

	using Texts = std::vector<std::string>;
}

TEST(GuiLogBufferTest, DrainReturnsEntriesInOrderAndEmptiesTheBuffer) {
	gui::LogBuffer buffer(10);
	buffer.push(makeEntry("first"));
	buffer.push(makeEntry("second", gui::LogLevel::Error));

	const auto batch = buffer.drain();
	ASSERT_EQ(2u, batch.entries.size());
	EXPECT_EQ("first", batch.entries[0].text);
	EXPECT_EQ("second", batch.entries[1].text);
	EXPECT_EQ(gui::LogLevel::Error, batch.entries[1].level);
	EXPECT_EQ(0u, batch.dropped);
	EXPECT_TRUE(buffer.drain().entries.empty());
}

TEST(GuiLogBufferTest, FullBufferDropsTheOldestEntriesAndCountsThem) {
	gui::LogBuffer buffer(2);
	for (const auto* text : { "a", "b", "c", "d" }) {
		buffer.push(makeEntry(text));
	}

	const auto batch = buffer.drain();
	ASSERT_EQ(2u, batch.entries.size());
	EXPECT_EQ("c", batch.entries[0].text);
	EXPECT_EQ("d", batch.entries[1].text);
	EXPECT_EQ(2u, batch.dropped);
	EXPECT_EQ(0u, buffer.drain().dropped);
}

TEST(GuiLogBufferTest, ClosedBufferDiscardsQueuedAndLaterEntries) {
	gui::LogBuffer buffer(10);
	buffer.push(makeEntry("before"));
	buffer.close();
	buffer.push(makeEntry("after"));

	EXPECT_TRUE(buffer.drain().entries.empty());
}

TEST(GuiLogBufferTest, ConcurrentPushesAreAllReceivedOrCountedAsDropped) {
	constexpr size_t threadCount = 4;
	constexpr size_t entriesPerThread = 5000;
	gui::LogBuffer buffer(64);
	std::atomic_size_t running = threadCount;
	std::vector<std::jthread> threads;
	for (size_t thread = 0; thread < threadCount; ++thread) {
		threads.emplace_back([&] {
			for (size_t entry = 0; entry < entriesPerThread; ++entry) {
				buffer.push(makeEntry("entry"));
			}
			--running;
		});
	}

	size_t total = 0;
	bool finished = false;
	while (!finished) {
		// Read before draining, so that the last drain runs after the last push.
		finished = running == 0;
		const auto batch = buffer.drain();
		EXPECT_LE(batch.entries.size(), 64u);
		total += batch.entries.size() + batch.dropped;
	}
	EXPECT_EQ(threadCount * entriesPerThread, total);
}

TEST(GuiLogHistoryTest, KeepsOnlyTheNewestLines) {
	gui::LogHistory history(2);
	EXPECT_EQ(0u, history.append(makeBatch({ makeEntry("a"), makeEntry("b") })));
	EXPECT_EQ(1u, history.append(makeBatch({ makeEntry("c") })));

	EXPECT_EQ((Texts { "b", "c" }), visibleTexts(history));
}

TEST(GuiLogHistoryTest, CountsOnlyTheDroppedLinesThatWereVisible) {
	gui::LogHistory history(3);
	gui::LogFilter filter;
	filter.search = "x";
	history.setFilter(filter);
	history.append(makeBatch({ makeEntry("x1"), makeEntry("other"), makeEntry("x2") }));

	EXPECT_EQ(1u, history.append(makeBatch({ makeEntry("x3"), makeEntry("x4") })));
	EXPECT_EQ((Texts { "x2", "x3", "x4" }), visibleTexts(history));
	// More new lines than the history holds: only the three that were shown count.
	EXPECT_EQ(3u, history.append(makeBatch({ makeEntry("x5"), makeEntry("x6"), makeEntry("x7"), makeEntry("x8") })));
}

TEST(GuiLogHistoryTest, SplitsMultilineEntriesAndKeepsTheirLevel) {
	gui::LogHistory history(10);
	history.append(makeBatch({ makeEntry("one\r\n\ntwo\n", gui::LogLevel::Error), makeEntry("") }));

	EXPECT_EQ((Texts { "one", "", "two", "" }), visibleTexts(history));
	EXPECT_EQ(gui::LogLevel::Error, history.visible()[2]->level);
}

TEST(GuiLogHistoryTest, ReportsDroppedEntries) {
	gui::LogHistory history(10);
	history.append(makeBatch({ makeEntry("a") }, 7));

	EXPECT_EQ((Texts { "(7 older log entries were not shown)", "a" }), visibleTexts(history));
}

TEST(GuiLogHistoryTest, FiltersByLevelAndByTextIgnoringCase) {
	gui::LogHistory history(10);
	history.append(makeBatch({ makeEntry("Player saved"), makeEntry("player failed", gui::LogLevel::Error), makeEntry("Map loaded") }));

	gui::LogFilter filter;
	filter.search = "PLAYER";
	history.setFilter(filter);
	EXPECT_EQ((Texts { "Player saved", "player failed" }), visibleTexts(history));

	filter.levels[static_cast<size_t>(gui::LogLevel::Info)] = false;
	history.setFilter(filter);
	EXPECT_EQ((Texts { "player failed" }), visibleTexts(history));

	history.append(makeBatch({ makeEntry("Player again"), makeEntry("Another PLAYER", gui::LogLevel::Warning) }));
	EXPECT_EQ((Texts { "player failed", "Another PLAYER" }), visibleTexts(history));

	history.setFilter({});
	EXPECT_EQ(5u, history.visible().size());
}

TEST(GuiLogHistoryTest, NumbersTheLinesInOrderAndNeverRepeatsANumber) {
	gui::LogHistory history(2);
	history.append(makeBatch({ makeEntry("a\nb"), makeEntry("c") }));
	const auto last = history.visible().back()->id;
	EXPECT_LT(history.visible().front()->id, last);

	history.clear();
	history.append(makeBatch({ makeEntry("d") }));
	EXPECT_LT(last, history.visible().front()->id);
}

TEST(GuiLogHistoryTest, ClearRemovesEverything) {
	gui::LogHistory history(10);
	history.append(makeBatch({ makeEntry("a") }));
	history.clear();

	EXPECT_EQ(0u, history.size());
	EXPECT_TRUE(history.visible().empty());
}

TEST(GuiLineAssemblerTest, JoinsPiecesAndKeepsTheUnfinishedLine) {
	gui::LineAssembler assembler;
	EXPECT_EQ(Texts {}, assembler.append("hel"));
	EXPECT_EQ((Texts { "hello", "", "world" }), assembler.append("lo\r\n\nworld\nre"));
	EXPECT_EQ((Texts { "rest" }), assembler.append("st\n"));
}

TEST(GuiLineAssemblerTest, FinishReturnsTheUnfinishedLineOnce) {
	gui::LineAssembler assembler;
	EXPECT_EQ((Texts { "line" }), assembler.append("line\nunfin"));
	EXPECT_EQ(Texts {}, assembler.append("ished"));
	EXPECT_EQ("unfinished", assembler.finish());
	EXPECT_EQ("", assembler.finish());
}

TEST(GuiLineAssemblerTest, RemovesACarriageReturnThatArrivesInAnotherPiece) {
	gui::LineAssembler assembler;
	EXPECT_EQ(Texts {}, assembler.append("line\r"));
	EXPECT_EQ((Texts { "line" }), assembler.append("\n"));
}
