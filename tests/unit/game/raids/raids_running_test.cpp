/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "raids_test_fixture.hpp"

namespace {
	using Texts = std::vector<std::string>;

	constexpr auto oneText = R"(<announce delay="1000" type="event" message="hi" />)";
}

class DisabledRaidsTest : public RaidsTest {
protected:
	DisabledRaidsTest() :
		RaidsTest(true) { }
};

TEST_F(RaidsTest, StartsByNameWithThreeResults) {
	loadSteps(oneText);
	auto &raids = g_game().raids;

	EXPECT_EQ(raids.startRaid("Other"), RETURNVALUE_NOSUCHRAIDEXISTS);
	EXPECT_EQ(raids.startRaid("tEST"), RETURNVALUE_NOERROR);
	EXPECT_EQ(raids.startRaid("Test"), RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING);
	EXPECT_EQ(raids.startRaid("Other"), RETURNVALUE_NOSUCHRAIDEXISTS);

	EXPECT_TRUE(runStep());
	EXPECT_FALSE(isRunning());
	// It stays in the list, although it does not repeat.
	EXPECT_EQ(raids.startRaid("Test"), RETURNVALUE_NOERROR);
}

TEST_F(RaidsTest, TheFirstRaidWithTheNameStarts) {
	writeRaid("first.xml", R"(<announce delay="1000" type="event" message="first" />)");
	writeRaid("second.xml", R"(<announce delay="1000" type="event" message="second" />)");
	writeList(R"(<raid name="Same" file="first.xml" interval2="1" margin="0" /><raid name="same" file="second.xml" interval2="1" margin="0" />)");
	ASSERT_TRUE(g_game().raids.loadFromXml());

	ASSERT_EQ(g_game().raids.startRaid("same"), RETURNVALUE_NOERROR);
	EXPECT_TRUE(runStep());
	EXPECT_EQ(getAnnouncements(), Texts({ "first" }));
}

TEST_F(RaidsTest, EachStepWaitsForTheOneBefore) {
	loadSteps(R"(
		<announce delay="9000" type="event" message="d" />
		<announce delay="2000" type="event" message="a" />
		<announce delay="5500" type="event" message="b" />
		<announce delay="5500" type="event" message="c" />
	)");
	ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);

	EXPECT_EQ(runStep(), 2000U);
	EXPECT_EQ(getAnnouncements(), Texts({ "a" }));
	EXPECT_EQ(runStep(), 3500U);
	// Steps with the same time still wait one second.
	EXPECT_EQ(runStep(), 1000U);
	EXPECT_EQ(runStep(), 3500U);
	EXPECT_EQ(getAnnouncements(), Texts({ "a", "b", "c", "d" }));
	EXPECT_FALSE(runStep());
}

TEST_F(RaidsTest, ARaidWithoutStepsEndsAtOnce) {
	loadSteps("");
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
	EXPECT_TRUE(hasLog("warning", "[Raids] Raid Test has no events"));
	EXPECT_FALSE(isRunning());
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
}

TEST_F(RaidsTest, AReloadStopsTheRaidThatIsRunning) {
	loadSteps(oneText);
	ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
	ASSERT_EQ(countScheduledSteps(), 1U);

	EXPECT_TRUE(g_game().raids.reload());
	EXPECT_EQ(countScheduledSteps(), 0U);
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
	EXPECT_EQ(countScheduledSteps(), 1U);
}

TEST_F(RaidsTest, AReloadWithABrokenFileLeavesNoRaids) {
	loadSteps(oneText);
	ASSERT_TRUE(g_game().raids.startup());

	writeList("<raid");
	EXPECT_FALSE(g_game().raids.reload());
	EXPECT_FALSE(g_game().raids.startup());
	EXPECT_FALSE(runCheck());
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOSUCHRAIDEXISTS);

	// The next load tries again.
	loadSteps(oneText);
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
}

TEST_F(RaidsTest, AScriptCanLoadTheRaidsAgain) {
	writeScript("test.lua", "function onRaid() reloadRaids() return true end");
	loadSteps(R"(<script delay="1000" script="test.lua" /><announce delay="2000" type="event" message="end" />)");
	ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);

	EXPECT_TRUE(runStep());
	EXPECT_FALSE(isRunning());
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
}

TEST_F(RaidsTest, ALoadInsideAnotherOneStays) {
	// The second load finds no function in the first script. The first raid must not call the one of the second script.
	writeScript("first.lua", "if not isRead then isRead = true function onRaid() result = 'first' return true end end");
	writeScript("second.lua", "if not isReloaded then isReloaded = true reloadRaids() end function onRaid() result = 'second' return true end");
	writeRaid("first.xml", R"(<script delay="1000" script="first.lua" />)");
	writeRaid("second.xml", R"(<script delay="1000" script="second.lua" />)");
	writeList(R"(<raid name="First" file="first.xml" interval2="1" margin="0" /><raid name="Second" file="second.xml" interval2="1" margin="0" />)");
	ASSERT_TRUE(g_game().raids.loadFromXml());

	EXPECT_EQ(g_game().raids.startRaid("First"), RETURNVALUE_NOERROR);
	EXPECT_TRUE(hasLog("warning", "[Raids] Raid First has no events"));
	ASSERT_FALSE(isRunning());

	EXPECT_EQ(g_game().raids.startRaid("Second"), RETURNVALUE_NOERROR);
	EXPECT_TRUE(runStep());
	EXPECT_EQ(takeLuaText("result"), "second");
}

TEST_F(RaidsTest, ALoadInsideAnotherOneThatFailsLeavesNoRaids) {
	writeScript("first.lua", "function onRaid() return true end");
	writeScript("second.lua", "local list = io.open('" + getRaidsDirectory() + "raids.xml', 'w') list:write('<raids') list:close() reloadRaids() function onRaid() return true end");
	writeRaid("first.xml", R"(<script delay="1000" script="first.lua" />)");
	writeRaid("second.xml", R"(<script delay="1000" script="second.lua" />)");
	writeList(R"(<raid name="First" file="first.xml" interval2="1" margin="0" /><raid name="Second" file="second.xml" interval2="1" margin="0" />)");

	EXPECT_FALSE(g_game().raids.loadFromXml());
	EXPECT_EQ(g_game().raids.startRaid("First"), RETURNVALUE_NOSUCHRAIDEXISTS);
	EXPECT_EQ(g_game().raids.startRaid("Second"), RETURNVALUE_NOSUCHRAIDEXISTS);
}

TEST_F(RaidsTest, AStepCanReplaceItsRaidByAnother) {
	// The script returns false, which must not end the new raid.
	writeScript("test.lua", "function onRaid() reloadRaids() result = startRaid('Second') return false end");
	writeRaid("first.xml", R"(<script delay="1000" script="test.lua" />)");
	writeRaid("second.xml", oneText);
	writeList(R"(<raid name="First" file="first.xml" interval2="1" margin="0" /><raid name="Second" file="second.xml" interval2="1" margin="0" />)");
	ASSERT_TRUE(g_game().raids.loadFromXml());
	ASSERT_EQ(g_game().raids.startRaid("First"), RETURNVALUE_NOERROR);

	EXPECT_TRUE(runStep());
	EXPECT_EQ(takeLuaText("result"), std::to_string(static_cast<int>(RETURNVALUE_NOERROR)));
	EXPECT_EQ(g_game().raids.startRaid("First"), RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING);
	EXPECT_EQ(runStep(), 1000U);
	EXPECT_EQ(getAnnouncements(), Texts({ "hi" }));
}

TEST_F(RaidsTest, AStepCannotStartAnotherRaid) {
	writeScript("test.lua", "function onRaid() result = startRaid('Test') return true end");
	loadSteps(R"(<script delay="1000" script="test.lua" />)");
	ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);

	EXPECT_TRUE(runStep());
	EXPECT_EQ(takeLuaText("result"), std::to_string(static_cast<int>(RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING)));
	EXPECT_FALSE(isRunning());
}

TEST_F(RaidsTest, TheCheckStartsARaidAndTakesItFromTheList) {
	loadSteps(oneText);
	ASSERT_TRUE(g_game().raids.startup());
	EXPECT_FALSE(g_game().raids.startup());

	EXPECT_EQ(runCheck(), 60000U);
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOSUCHRAIDEXISTS);
	EXPECT_EQ(runStep(), 1000U);
	EXPECT_EQ(getAnnouncements(), Texts({ "hi" }));

	// The checks go on, now without raids.
	EXPECT_EQ(runCheck(), 60000U);
	EXPECT_FALSE(isRunning());
	EXPECT_EQ(runCheck(), 60000U);
}

TEST_F(RaidsTest, ARaidThatRepeatsStaysInTheList) {
	loadSteps(oneText, R"(repeat="yes")");
	ASSERT_TRUE(g_game().raids.startup());

	for (int time = 0; time < 2; ++time) {
		EXPECT_TRUE(runCheck());
		// Nothing else starts while it runs.
		EXPECT_TRUE(runCheck());
		EXPECT_EQ(countScheduledSteps(), 1U);
		EXPECT_TRUE(runStep());
	}
	EXPECT_EQ(getAnnouncements(), Texts({ "hi", "hi" }));
}

TEST_F(RaidsTest, TheCheckRespectsTheMarginAndTheOrder) {
	writeRaid("test.xml", oneText);
	writeList(R"(
		<raid name="Resting" file="test.xml" interval2="1" margin="1000" />
		<raid name="Chosen" file="test.xml" interval2="1" margin="0" />
		<raid name="Later" file="test.xml" interval2="1" margin="0" />
	)");
	ASSERT_TRUE(g_game().raids.loadFromXml());
	ASSERT_TRUE(g_game().raids.startup());

	EXPECT_TRUE(runCheck());
	EXPECT_TRUE(isRunning());
	// Only the raid that was chosen left the list.
	EXPECT_EQ(g_game().raids.startRaid("Chosen"), RETURNVALUE_NOSUCHRAIDEXISTS);
	EXPECT_EQ(g_game().raids.startRaid("Resting"), RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING);
	EXPECT_EQ(g_game().raids.startRaid("Later"), RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING);
}

TEST_F(RaidsTest, ClearStopsTheChecks) {
	loadSteps(oneText);
	ASSERT_TRUE(g_game().raids.startup());
	g_game().raids.clear();
	EXPECT_FALSE(runCheck());
	EXPECT_FALSE(g_game().raids.startup());
}

TEST_F(RaidsTest, ADispatcherThatRefusesEndsTheRaid) {
	loadSteps(oneText);
	stopDispatcher();

	EXPECT_FALSE(g_game().raids.startup());
	EXPECT_TRUE(hasLog("warning", "[Raids] Failed to schedule raid checks"));
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
	EXPECT_TRUE(hasLog("warning", "[Raids] Failed to schedule the first event for raid Test"));
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
}

TEST_F(DisabledRaidsTest, NothingIsLoadedOrStarted) {
	loadSteps(oneText);
	EXPECT_FALSE(g_game().raids.startup());
	EXPECT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOSUCHRAIDEXISTS);
	EXPECT_TRUE(g_game().raids.reload());
}
