/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_file.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {
	class GuiLogFileTest : public ::testing::Test {
	protected:
		void SetUp() override {
			directory = std::filesystem::temp_directory_path() / ("canary-log-file-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			path = directory / "logs" / "canary.log";
		}
		void TearDown() override {
			std::error_code error;
			std::filesystem::remove_all(directory, error);
		}

		static std::string read(const std::filesystem::path &file) {
			std::ifstream stream(file, std::ios::binary);
			return { std::istreambuf_iterator<char>(stream), {} };
		}
		[[nodiscard]] size_t countFiles() const {
			return static_cast<size_t>(std::distance(std::filesystem::directory_iterator(path.parent_path()), {}));
		}
		static gui::LogEntry makeEntry(std::string text, gui::LogLevel level = gui::LogLevel::Info) {
			return { std::chrono::system_clock::now(), level, std::move(text) };
		}

		std::filesystem::path directory;
		std::filesystem::path path;
	};
}

TEST_F(GuiLogFileTest, CreatesTheFolderAndWritesUtf8AtOnce) {
	gui::LogFile file(path, 1000);
	ASSERT_TRUE(file.isOpen());
	file.write(makeEntry("ol\xE1", gui::LogLevel::Warning));
	// Still open: the entry must not wait for the file to be closed.
	EXPECT_TRUE(read(path).ends_with("] [warning] ol\xC3\xA1\n"));
}

TEST_F(GuiLogFileTest, ContinuesTheFileOfThePreviousRun) {
	gui::LogFile(path, 1000).write(makeEntry("first"));
	gui::LogFile(path, 1000).write(makeEntry("second"));
	const auto text = read(path);
	EXPECT_LT(text.find("first"), text.find("second"));
	EXPECT_NE(std::string::npos, text.find("second"));
	EXPECT_EQ(1, countFiles());
}

TEST_F(GuiLogFileTest, KeepsALargeFileUnderAnotherName) {
	gui::LogFile(path, 1000).write(makeEntry(std::string(2000, 'x')));
	gui::LogFile(path, 1000).write(makeEntry("new"));
	EXPECT_EQ(2, countFiles());
	EXPECT_LT(std::filesystem::file_size(path), 1000);
	EXPECT_NE(std::string::npos, read(path).find("new"));
}

TEST_F(GuiLogFileTest, IgnoresWritesWhenTheFileCannotBeOpened) {
	std::filesystem::create_directories(path);
	gui::LogFile file(path, 1000);
	EXPECT_FALSE(file.isOpen());
	file.write(makeEntry("lost"));
}

TEST_F(GuiLogFileTest, KeepsLinesWholeWhenSeveralThreadsWrite) {
	{
		gui::LogFile file(path, 1000000);
		std::vector<std::jthread> threads;
		for (int thread = 0; thread < 4; ++thread) {
			threads.emplace_back([&file] {
				for (int line = 0; line < 100; ++line) {
					file.write(makeEntry("complete line"));
				}
			});
		}
	}
	const auto text = read(path);
	EXPECT_EQ(400, std::ranges::count(text, '\n'));
	size_t complete = 0;
	for (size_t position = 0; (position = text.find("] [info] complete line\n", position)) != std::string::npos; ++position) {
		++complete;
	}
	EXPECT_EQ(400, complete);
}
