/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/scheduling/dispatcher.hpp"
#include "lib/logging/in_memory_logger.hpp"
#include "lib/thread/thread_pool.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <gtest/gtest.h>
	#include <future>
	#include <memory>
	#include <vector>
#endif

using namespace std::chrono_literals;

class DispatcherWakeTest : public ::testing::Test {
protected:
	void SetUp() override {
		dispatcher.init();
	}

	void TearDown() override {
		dispatcher.shutdown();
		threadPool.wait_for_tasks();
	}

private:
	struct Instance {
		ThreadPool threadPool { g_logger() };
		Dispatcher dispatcher { threadPool };
	};

	// init() leaves callbacks to the dispatcher in services that outlive the test, so it stays until the process ends.
	static Instance &createInstance() {
		static std::vector<std::unique_ptr<Instance>> instances;
		return *instances.emplace_back(std::make_unique<Instance>());
	}

	Instance &instance = createInstance();

protected:
	ThreadPool &threadPool = instance.threadPool;
	Dispatcher &dispatcher = instance.dispatcher;
};

// Each event is added right after the one before it ran, while the dispatcher is about to sleep.
TEST_F(DispatcherWakeTest, RunsAnEventAddedWhileFallingAsleep) {
	constexpr auto NEXT_SCHEDULED_EVENT = 60000;
	dispatcher.scheduleEvent(
		NEXT_SCHEDULED_EVENT, [] {}, "DispatcherWakeTest::nextScheduled"
	);

	for (int event = 0; event < 50000; ++event) {
		const auto ran = std::make_shared<std::promise<void>>();
		const auto done = ran->get_future();
		ASSERT_TRUE(dispatcher.addEvent([ran] { ran->set_value(); }, "DispatcherWakeTest::event"));
		ASSERT_EQ(std::future_status::ready, done.wait_for(5s)) << "event " << event << " waited for the next scheduled event";
	}
}
