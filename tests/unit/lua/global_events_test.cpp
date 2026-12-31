/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "creatures/creatures_definitions.hpp"
#include "game/game_definitions.hpp"
#include "lua/global/globalevent.hpp"
#include "utils/tools.hpp"

#include <cstdlib>
#include <ctime>

namespace {
	/// The local clock is UTC while it lives.
	class UtcTimezone {
	public:
		UtcTimezone() {
			if (const char* previous = std::getenv("TZ")) {
				m_previous = previous;
			}
			set("UTC0");
		}

		~UtcTimezone() {
			set(m_previous ? m_previous->c_str() : nullptr);
		}

		UtcTimezone(const UtcTimezone &) = delete;
		UtcTimezone &operator=(const UtcTimezone &) = delete;

	private:
		static void set(const char* timezone) {
#if defined(_WIN32) || defined(_WIN64)
			EXPECT_EQ(0, _putenv_s("TZ", timezone ? timezone : ""));
			_tzset();
#else
			EXPECT_EQ(0, timezone ? setenv("TZ", timezone, 1) : unsetenv("TZ"));
			tzset();
#endif
		}

		std::optional<std::string> m_previous;
	};
}

class GlobalEventsTest : public ScriptEventsTest {
protected:
	/// Registers an event that writes its name and arguments and then runs the body. It returns what register() answers.
	std::string registerEvent(const std::string &name, const std::string &setup, const std::string &body = "return true") const {
		return run(fmt::format("local event = GlobalEvent('{0}') event:{1} event:onThink(function(...) write('{0}', ...) {2} end) return tostring(event:register())", name, setup, body));
	}

	[[nodiscard]] static std::shared_ptr<GlobalEvent> getEvent(GlobalEvent_t type, const std::string &name) {
		const auto events = g_globalEvents().getEventMap(type);
		const auto it = events.find(name);
		EXPECT_NE(events.end(), it) << name;
		return it != events.end() ? it->second : std::make_shared<GlobalEvent>();
	}
};

using Texts = std::vector<std::string>;

TEST_F(GlobalEventsTest, TheTableAndTheMethodsHaveTheSameKinds) {
	for (const auto &kind : globalEventKinds) {
		EXPECT_EQ("function", run(fmt::format("return type(GlobalEvent.{})", kind.callbackName)));
		if (!kind.word.empty()) {
			EXPECT_EQ("true", run(fmt::format("return tostring(GlobalEvent('Kind'):type('{}'))", kind.word)));
			EXPECT_EQ(kind.type, getGlobalEventType(kind.word));
		}
	}
	EXPECT_EQ(GLOBALEVENT_PERIODCHANGE, getGlobalEventType("PeriodChange"));
	for (const std::string word : { "", "timer", "think" }) {
		EXPECT_EQ("false", run(fmt::format("return tostring(GlobalEvent('Kind'):type('{}'))", word)));
	}
	EXPECT_EQ(1U, countLogs("error", "[GlobalEventFunctions::luaGlobalEventType] - Invalid type for global event: timer"));
}

TEST_F(GlobalEventsTest, EachKindReceivesItsArguments) {
	EXPECT_EQ("true", registerEvent("think", "interval(1000)"));
	EXPECT_EQ("true", registerEvent("time", "time('06:30')"));
	EXPECT_EQ("true", registerEvent("save", "type('save')"));
	EXPECT_EQ("true", registerEvent("record", "type('record')"));
	EXPECT_EQ("true", registerEvent("period", "type('periodchange')"));

	EXPECT_TRUE(getEvent(GLOBALEVENT_NONE, "think")->executeEvent());
	EXPECT_TRUE(getEvent(GLOBALEVENT_TIMER, "time")->executeEvent());
	EXPECT_TRUE(getEvent(GLOBALEVENT_SAVE, "save")->executeEvent());
	EXPECT_TRUE(getEvent(GLOBALEVENT_RECORD, "record")->executeRecord(20, 10));
	EXPECT_TRUE(getEvent(GLOBALEVENT_PERIODCHANGE, "period")->executePeriodChange(LIGHT_STATE_SUNSET, LightInfo(200, 215)));
	EXPECT_EQ((Texts { "think 1000", fmt::format("time {}", 6 * 65536), "save", "record 20 10", "period 2 200" }), takeTexts());
}

TEST_F(GlobalEventsTest, AnOccasionRunsItsEventsByName) {
	EXPECT_EQ("true", registerEvent("b", "type('startup')", "return false"));
	EXPECT_EQ("true", registerEvent("a", "type('startup')", "error('broken')"));
	EXPECT_EQ("true", registerEvent("c", "type('save')"));
	EXPECT_EQ("true", registerEvent("d", "type('shutdown')"));

	g_globalEvents().startup();
	EXPECT_EQ((Texts { "a", "b" }), takeTexts());
	g_globalEvents().save();
	g_globalEvents().shutdown();
	EXPECT_EQ((Texts { "c", "d" }), takeTexts());
}

TEST_F(GlobalEventsTest, AnOccasionAcceptsChangesWhileItRuns) {
	EXPECT_EQ("true", registerEvent("b", "type('save')", "act() write('end of b')"));
	EXPECT_EQ("true", registerEvent("d", "type('save')"));
	setAction([this] {
		EXPECT_EQ("true", registerEvent("a", "type('save')"));
		EXPECT_EQ("true", registerEvent("c", "type('save')"));
	});
	g_globalEvents().save();
	EXPECT_EQ((Texts { "b", "end of b", "c", "d" }), takeTexts());

	setAction([] { g_globalEvents().clear(); });
	g_globalEvents().save();
	EXPECT_EQ((Texts { "a", "b", "end of b" }), takeTexts());
	g_globalEvents().save();
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(GlobalEventsTest, ANameIsUsedOnceInEachPlace) {
	EXPECT_EQ("true", registerEvent("Name", "type('startup')"));
	EXPECT_EQ("false", registerEvent("Name", "type('save')"));
	EXPECT_EQ("true", registerEvent("Name", "interval(1000)"));
	EXPECT_EQ("false", registerEvent("Name", "interval(500)"));
	EXPECT_EQ("true", registerEvent("Name", "time('10:00')"));
	EXPECT_EQ("false", registerEvent("Name", "time('11:00')"));
	EXPECT_EQ(3U, countLogs("warning", "Duplicate registered globalevent with name: Name"));

	g_globalEvents().clear();
	EXPECT_EQ(0U, countWakeUps("GlobalEvents::think") + countWakeUps("GlobalEvents::timer"));
	EXPECT_EQ("true", registerEvent("Name", "type('save')"));
}

TEST_F(GlobalEventsTest, AnEventWithoutKindNeedsAnInterval) {
	EXPECT_EQ("false", registerEvent("Name", "interval(0)"));
	EXPECT_EQ(1U, countLogs("error", " - No interval for globalevent with name Name"));
	EXPECT_EQ("false", run("local event = GlobalEvent('Name') event:interval(1000) return tostring(event:register())"));
	EXPECT_EQ(1U, getLogger().logCount());
}

TEST_F(GlobalEventsTest, TheIntervalJoinsTheBitsAndCountsFromTheLastCall) {
	EXPECT_EQ("true", registerEvent("Name", "interval(1000) event:interval(500)"));
	const auto event = getEvent(GLOBALEVENT_NONE, "Name");
	EXPECT_EQ(1020U, event->getInterval());
	EXPECT_EQ(OTSYS_TIME() + 500, event->getNextExecution());
}

TEST_F(GlobalEventsTest, ATimeIsTheNextMomentOfTheLocalClock) {
	// Without daylight saving, so the clock always shows the time that was asked.
	const UtcTimezone timezone;
	const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
	for (const std::string time : { "00:00", "06:30:15", "23:59:59" }) {
		EXPECT_EQ("true", registerEvent(time, "time('" + time + "')"));
		const auto next = getEvent(GLOBALEVENT_TIMER, time)->getNextExecution();
		EXPECT_GE(next, now) << time;
		EXPECT_LE(next, now + 86'400 + 5) << time;

		std::tm local {};
#if defined(_WIN32) || defined(_WIN64)
		ASSERT_EQ(0, localtime_s(&local, &next));
#else
		const std::time_t moment = next;
		ASSERT_NE(nullptr, localtime_r(&moment, &local));
#endif
		const auto expected = parseTimeOfDay(time);
		ASSERT_TRUE(expected);
		EXPECT_EQ(expected->hours().count(), local.tm_hour);
		EXPECT_EQ(expected->minutes().count(), local.tm_min);
		EXPECT_EQ(expected->seconds().count(), local.tm_sec);
	}
}

TEST_F(GlobalEventsTest, AnotherObjectGivesNil) {
	for (const std::string method : { "type", "register", "time", "interval", "onThink" }) {
		EXPECT_EQ("nil", run(fmt::format("return tostring(GlobalEvent.{}(CreatureEvent('Other'), '1'))", method))) << method;
	}
}
