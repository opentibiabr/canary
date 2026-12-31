/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "lua/global/global_event_agenda.hpp"
#include "lua/global/globalevent.hpp"

// The agendas with a clock that the test moves. The events of the server use the same rules with the real clocks.
class GlobalEventAgendaTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		s_now = 100'000;
	}

	static std::shared_ptr<GlobalEventAgenda> createAgenda(GlobalEventAgenda::Rules rules) {
		rules.getNow = [] { return s_now; };
		return std::make_shared<GlobalEventAgenda>(rules);
	}

	/// An event that writes its name when it runs.
	[[nodiscard]] std::shared_ptr<GlobalEvent> createEvent(const std::string &name, uint32_t interval, int64_t nextExecution, const std::string &body = "return true") const {
		auto event = std::make_shared<GlobalEvent>();
		event->setName(name);
		event->addIntervalBits(interval);
		event->setNextExecution(nextExecution);
		pushFunction(fmt::format("write('{}') {}", name, body));
		EXPECT_TRUE(event->bindFunction());
		return event;
	}

	static std::optional<uint32_t> runThink() {
		return runWakeUp("GlobalEvents::think");
	}
	static std::optional<uint32_t> runTimer() {
		return runWakeUp("GlobalEvents::timer");
	}

	inline static int64_t s_now = 0;
};

using Names = std::vector<std::string>;

TEST_F(GlobalEventAgendaTest, TheEventsRunByNameWhenTheyAreDue) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("b", 1000, s_now)));
	EXPECT_TRUE(agenda->add(createEvent("a", 3000, s_now)));
	EXPECT_TRUE(agenda->add(createEvent("c", 5000, s_now + 1)));

	EXPECT_EQ(SCHEDULER_MINTICKS, runThink());
	EXPECT_EQ((Names { "a", "b" }), takeTexts());

	s_now += 1;
	EXPECT_EQ(1U, runThink());
	EXPECT_EQ((Names { "c" }), takeTexts());

	s_now += 999;
	EXPECT_EQ(999U, runThink());
	EXPECT_EQ((Names { "b" }), takeTexts());
}

// The next moment is counted from the planned one, so an event that is late runs in each wake-up until it is on time.
TEST_F(GlobalEventAgendaTest, ALateEventRunsOncePerWakeUpAndAsksForAWholeInterval) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	const auto fast = createEvent("fast", 1000, s_now - 30'000);
	const auto slow = createEvent("slow", 3000, s_now - 5000);
	EXPECT_TRUE(agenda->add(fast));
	EXPECT_TRUE(agenda->add(slow));

	EXPECT_EQ(SCHEDULER_MINTICKS, runThink());
	EXPECT_EQ(s_now - 29'000, fast->getNextExecution());
	EXPECT_EQ(s_now - 2000, slow->getNextExecution());

	EXPECT_EQ((Names { "fast", "slow" }), takeTexts());

	for (const auto &expected : { Names { "fast", "slow" }, Names { "fast", "slow" }, Names { "fast" }, Names { "fast", "slow" }, Names { "fast" } }) {
		s_now += 1000;
		EXPECT_EQ(1000U, runThink());
		EXPECT_EQ(expected, takeTexts());
	}
	EXPECT_EQ(s_now - 29'000, fast->getNextExecution());
}

TEST_F(GlobalEventAgendaTest, AThinkThatAnswersFalseIsReportedAndStays) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 1000, s_now, "return false")));
	runThink();
	EXPECT_EQ(1U, countLogs("error", "[GlobalEvents::think] - Failed to execute event: a"));
	EXPECT_EQ(1U, agenda->getEvents().size());
	EXPECT_EQ(1000U, runThink());
}

TEST_F(GlobalEventAgendaTest, ATimerRunsOncePerDayUntilItAnswersFalse) {
	const auto agenda = createAgenda(GlobalEventAgenda::timerRules);
	const auto daily = createEvent("daily", 0, s_now - 10);
	EXPECT_TRUE(agenda->add(daily));
	EXPECT_TRUE(agenda->add(createEvent("once", 0, s_now, "return false")));

	EXPECT_EQ(SCHEDULER_MINTICKS, runTimer());
	EXPECT_EQ((Names { "daily", "once" }), takeTexts());
	EXPECT_EQ(1U, agenda->getEvents().size());
	EXPECT_EQ(s_now - 10 + 86'400, daily->getNextExecution());
	EXPECT_EQ(0U, countLogs("error", "") + countLogs("warning", ""));

	s_now += 86'400;
	EXPECT_EQ(86'400'000U, runTimer());
	EXPECT_EQ((Names { "daily" }), takeTexts());
}

TEST_F(GlobalEventAgendaTest, AnAgendaWithoutEventsAsksForNothing) {
	const auto agenda = createAgenda(GlobalEventAgenda::timerRules);
	EXPECT_TRUE(agenda->add(createEvent("once", 0, s_now, "return false")));
	runTimer();
	EXPECT_EQ(std::nullopt, runTimer());

	EXPECT_TRUE(agenda->add(createEvent("again", 0, s_now)));
	EXPECT_EQ(SCHEDULER_MINTICKS, runTimer());
}

TEST_F(GlobalEventAgendaTest, TheWaitsHaveLimits) {
	constexpr auto maxDelay = std::numeric_limits<uint32_t>::max();
	const auto think = GlobalEventAgenda::thinkRules.toDelay;
	EXPECT_EQ(0U, think(-1));
	EXPECT_EQ(1U, think(1));
	EXPECT_EQ(maxDelay, think(int64_t { maxDelay } + 1));

	const auto timer = GlobalEventAgenda::timerRules.toDelay;
	EXPECT_EQ(1000U, timer(-5));
	EXPECT_EQ(1000U, timer(1));
	EXPECT_EQ(2000U, timer(2));
	EXPECT_EQ(4'294'967'000U, timer(4'294'967));
	EXPECT_EQ(maxDelay, timer(4'294'968));
}

TEST_F(GlobalEventAgendaTest, ANewEventDoesNotBringForwardThePendingWakeUp) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("slow", 60'000, s_now)));
	runThink();
	EXPECT_TRUE(agenda->add(createEvent("fast", 100, s_now)));
	EXPECT_FALSE(agenda->add(createEvent("fast", 100, s_now)));
	EXPECT_EQ(60'000U, runThink());
}

// Two wake-ups at the same time would be two chains, and clear() can cancel only one of them.
TEST_F(GlobalEventAgendaTest, AnEventRegisteredInsideACallbackLeavesOneWakeUp) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("b", 1000, s_now, "act() return true")));
	setAction([this, &agenda] {
		EXPECT_TRUE(agenda->add(createEvent("a", 500, s_now)));
		EXPECT_TRUE(agenda->add(createEvent("c", 500, s_now)));
		setAction(nullptr);
	});
	runThink();
	EXPECT_EQ((Names { "b", "c" }), takeTexts());
	EXPECT_EQ(1U, countWakeUps("GlobalEvents::think"));

	EXPECT_EQ(SCHEDULER_MINTICKS, runThink());
	EXPECT_EQ((Names { "a" }), takeTexts());
	EXPECT_EQ(500U, runThink());
	EXPECT_EQ(1U, countWakeUps("GlobalEvents::think"));
}

TEST_F(GlobalEventAgendaTest, ClearInsideACallbackStopsEverything) {
	const auto agenda = createAgenda(GlobalEventAgenda::timerRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 0, s_now)));
	EXPECT_TRUE(agenda->add(createEvent("b", 0, s_now, "act() write('end of b') return false")));
	EXPECT_TRUE(agenda->add(createEvent("c", 0, s_now)));
	setAction([&agenda] { agenda->clear(); });

	runTimer();
	EXPECT_EQ((Names { "a", "b", "end of b" }), takeTexts());
	EXPECT_TRUE(agenda->getEvents().empty());
	EXPECT_EQ(0U, countWakeUps("GlobalEvents::timer"));
}

// This is what a reload of the scripts does.
TEST_F(GlobalEventAgendaTest, ClearAndRegisterInsideACallbackLeaveTheNewEventsAndOneWakeUp) {
	const auto agenda = createAgenda(GlobalEventAgenda::timerRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 0, s_now)));
	EXPECT_TRUE(agenda->add(createEvent("b", 0, s_now, "act() return false")));
	setAction([this, &agenda] {
		agenda->clear();
		for (const std::string name : { "a", "b", "c" }) {
			EXPECT_TRUE(agenda->add(createEvent(name, 0, s_now + 20)));
		}
	});

	runTimer();
	EXPECT_EQ((Names { "a", "b" }), takeTexts());
	EXPECT_EQ(3U, agenda->getEvents().size());
	EXPECT_EQ(1U, countWakeUps("GlobalEvents::timer"));
	EXPECT_EQ(SCHEDULER_MINTICKS, runTimer());
	EXPECT_EQ(20'000U, runTimer());
}

TEST_F(GlobalEventAgendaTest, ClearCancelsTheWakeUp) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 1000, s_now)));
	agenda->clear();
	EXPECT_EQ(std::nullopt, runThink());
	EXPECT_TRUE(agenda->add(createEvent("a", 1000, s_now)));
	EXPECT_EQ(SCHEDULER_MINTICKS, runThink());
}

TEST_F(GlobalEventAgendaTest, AWakeUpAfterTheAgendaIsGoneDoesNothing) {
	auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 1000, s_now)));
	agenda.reset();
	EXPECT_EQ(SCHEDULER_MINTICKS, runThink());
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(GlobalEventAgendaTest, ARefusedWakeUpIsReported) {
	const auto agenda = createAgenda(GlobalEventAgenda::thinkRules);
	EXPECT_TRUE(agenda->add(createEvent("a", 1000, s_now, "act() return true")));
	setAction([] { stopDispatcher(); });
	runThink();
	EXPECT_EQ(1U, countLogs("warning", "[GlobalEvents::think] Failed to reschedule think events"));

	EXPECT_FALSE(agenda->add(createEvent("b", 1000, s_now)));
	EXPECT_EQ(1U, countLogs("warning", "[GlobalEvents::registerLuaEvent] Failed to schedule think event b"));
	EXPECT_EQ(1U, agenda->getEvents().size());
}
