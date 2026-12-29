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
	#include <filesystem>
	#include <fstream>
	#include <memory>
#endif

#include "game/game.hpp"
#include "lib/logging/in_memory_logger.hpp"
#include "lua/creature/raids.hpp"
#include "lua/test_lua_environment.hpp"

namespace {
	class RaidsTest : public ::testing::Test {
	protected:
		void SetUp() override {
			previousTestContainer = DI::getTestContainer();
			injector = std::make_unique<di::extension::injector<>>();
			InMemoryLogger::install(*injector);
			TestLuaEnvironment::install(*injector);
			DI::setTestContainer(injector.get());
			g_luaEnvironment().getLuaState();

			file = std::filesystem::current_path() / "canary_raids_test.xml";
			std::ofstream(file) << R"(<raid><announce delay="1000" type="event" message="The raid starts." /></raid>)";
		}

		void TearDown() override {
			std::filesystem::remove(file);
			DI::setTestContainer(previousTestContainer);
			injector.reset();
		}

		[[nodiscard]] std::string getFileName() const {
			return file.string();
		}

	private:
		std::filesystem::path file;
		di::extension::injector<>* previousTestContainer = nullptr;
		std::unique_ptr<di::extension::injector<>> injector;
	};

	// The same as a script that reloads the raids and then starts another one.
	class ReplaceRaidEvent final : public RaidEvent {
	public:
		explicit ReplaceRaidEvent(std::shared_ptr<Raid> newRaid) :
			m_newRaid(std::move(newRaid)) { }

		bool executeEvent() override {
			g_game().raids.clear();
			g_game().raids.setRunning(m_newRaid);
			return true;
		}

	private:
		std::shared_ptr<Raid> m_newRaid;
	};
}

// A raid that does not repeat leaves the list when it starts, and then only the running raid keeps it.
TEST_F(RaidsTest, ReloadStopsTheRunningRaidThatIsNotInTheList) {
	auto &raids = g_game().raids;
	auto raid = std::make_shared<Raid>("Test", 60, 0, false);
	ASSERT_TRUE(raid->loadFromXml(getFileName()));
	const std::weak_ptr<RaidEvent> event = raid->getNextRaidEvent();
	const std::weak_ptr<Raid> weakRaid = raid;

	raids.setRunning(raid);
	raid->startRaid();
	raid.reset();
	ASSERT_FALSE(weakRaid.expired());

	raids.clear();

	EXPECT_EQ(raids.getRunning(), nullptr);
	EXPECT_TRUE(weakRaid.expired());
	// The scheduled call keeps the event, so it is only released if the call was cancelled.
	EXPECT_TRUE(event.expired());
}

TEST_F(RaidsTest, ReplacedRaidDoesNotStopTheNewOne) {
	auto &raids = g_game().raids;
	const auto oldRaid = std::make_shared<Raid>("Old", 60, 0, false);
	const auto newRaid = std::make_shared<Raid>("New", 60, 0, false);

	raids.setRunning(oldRaid);
	oldRaid->executeRaidEvent(std::make_shared<ReplaceRaidEvent>(newRaid));
	EXPECT_EQ(raids.getRunning(), newRaid);

	raids.clear();
}
