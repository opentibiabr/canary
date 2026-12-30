/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "raids_test_fixture.hpp"

#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
	#include <variant>
#endif

class RaidReaderTest : public RaidsTest {
protected:
	void SetUp() override {
		RaidsTest::SetUp();
		m_scripts = std::make_unique<LuaScriptInterface>("Raid Reader Test");
		ASSERT_TRUE(m_scripts->initState());
	}

	void TearDown() override {
		m_scripts.reset();
		RaidsTest::TearDown();
	}

	[[nodiscard]] std::vector<Raid> readList(const std::string &entries) const {
		writeList(entries);
		auto raids = readRaids(getRaidsDirectory(), *m_scripts);
		EXPECT_TRUE(raids.has_value());
		return raids ? std::move(*raids) : std::vector<Raid> {};
	}

	[[nodiscard]] std::vector<RaidStep> readFile(const std::string &steps) const {
		writeRaid("test.xml", steps);
		auto raids = readList(R"(<raid name="Test" file="test.xml" interval2="1" margin="0" />)");
		EXPECT_EQ(raids.size(), 1U);
		return raids.empty() ? std::vector<RaidStep> {} : std::move(raids.front().steps);
	}

	[[nodiscard]] std::optional<RaidArea> readArea(const std::string &attributes, const std::string &groups = {}) const {
		auto steps = readFile(fmt::format("<areaspawn delay=\"1000\" {}>{}</areaspawn>", attributes, groups));
		return steps.size() == 1 ? std::optional(std::get<RaidArea>(std::move(steps.front().action))) : std::nullopt;
	}

	// The step is left out, with this log and the one that tells where it is.
	void expectRefused(const std::string &step, const std::string &element, const std::string &log) const {
		EXPECT_TRUE(readFile(step).empty()) << step;
		EXPECT_TRUE(hasLog("error", log)) << log;
		EXPECT_TRUE(hasLog("error", fmt::format("[Raids] In file: {}test.xml, eventNode: {}", getRaidsDirectory(), element))) << step;
	}

	[[nodiscard]] LuaScriptInterface &getScripts() const {
		return *m_scripts;
	}

private:
	std::unique_ptr<LuaScriptInterface> m_scripts;
};

TEST_F(RaidReaderTest, ReadsTheAttributesOfARaid) {
	writeRaid("test.xml", "");
	const auto raids = readList(R"(<raid name="Orcs" file="test.xml" interval2="2" margin="3" repeat="yes" />)");

	ASSERT_EQ(raids.size(), 1U);
	EXPECT_EQ(raids.front().name, "Orcs");
	EXPECT_EQ(raids.front().interval, 120U);
	EXPECT_EQ(raids.front().margin, 180000U);
	EXPECT_TRUE(raids.front().repeats);
	EXPECT_TRUE(raids.front().steps.empty());
}

TEST_F(RaidReaderTest, UsesTheDefaultsOfARaid) {
	writeRaid("Orcs.xml", R"(<announce delay="1000" type="event" message="hi" />)");
	const auto raids = readList(R"(<raid name="Orcs" interval2="1" />)");

	ASSERT_EQ(raids.size(), 1U);
	EXPECT_EQ(raids.front().margin, 0U);
	EXPECT_FALSE(raids.front().repeats);
	EXPECT_EQ(raids.front().steps.size(), 1U);
	EXPECT_TRUE(hasLog("warning", "[Raids] 'file' tag missing for raid: Orcs using default: Orcs.xml"));
	EXPECT_TRUE(hasLog("warning", "[Raids] 'margin' tag missing for raid: Orcs"));
}

TEST_F(RaidReaderTest, LeavesOutOnlyTheWrongRaids) {
	writeRaid("test.xml", "");
	const auto raids = readList(R"(
		<raid file="test.xml" interval2="1" margin="0" />
		<raid name="NoInterval" file="test.xml" margin="0" />
		<raid name="ZeroInterval" file="test.xml" interval2="0" margin="0" />
		<raid name="NoFile" file="absent.xml" interval2="1" margin="0" />
		<raid name="Second" file="test.xml" interval2="1" margin="0" />
		<anything name="First" file="test.xml" interval2="1" margin="0" />
	)");

	ASSERT_EQ(raids.size(), 2U);
	EXPECT_EQ(raids[0].name, "Second");
	EXPECT_EQ(raids[1].name, "First");
	EXPECT_TRUE(hasLog("error", "[Raids] 'name' tag missing for raid"));
	EXPECT_TRUE(hasLog("error", "[Raids] 'interval2' tag missing or zero (would divide by 0) for raid: NoInterval"));
	EXPECT_TRUE(hasLog("error", "[Raids] 'interval2' tag missing or zero (would divide by 0) for raid: ZeroInterval"));
	EXPECT_TRUE(hasLog("error", "[Raids] Failed to load raid: NoFile"));
}

TEST_F(RaidReaderTest, GivesNothingWithoutTheListOfRaids) {
	EXPECT_FALSE(readRaids(getRaidsDirectory(), getScripts()).has_value());

	writeList("<raid");
	EXPECT_FALSE(readRaids(getRaidsDirectory(), getScripts()).has_value());
}

TEST_F(RaidReaderTest, OrdersTheStepsByTimeAndThenByTheFile) {
	std::string steps = R"(<announce delay="9000" type="event" message="last" />)";
	std::vector<std::string> expected { "first" };
	// Many steps with the same time, because a sort that is not stable can still keep the order of a few.
	for (int index = 0; index < 50; ++index) {
		steps += fmt::format(R"(<announce delay="5000" type="event" message="{}" />)", index);
		expected.push_back(std::to_string(index));
	}
	steps += R"(<announce delay="2000" type="event" message="first" />)";
	expected.emplace_back("last");

	std::vector<std::string> texts;
	for (const auto &step : readFile(steps)) {
		texts.push_back(std::get<RaidAnnouncement>(step.action).text);
	}
	EXPECT_EQ(texts, expected);
}

TEST_F(RaidReaderTest, TheTimeOfAStepIsAtLeastOneSecond) {
	const std::vector<std::pair<std::string, uint32_t>> cases { { "0", 1000 }, { "999", 1000 }, { "1001", 1001 }, { "5s", 1000 }, { "text", 1000 } };
	for (const auto &[delay, time] : cases) {
		const auto steps = readFile(fmt::format(R"(<announce delay="{}" type="event" message="hi" />)", delay));
		ASSERT_EQ(steps.size(), 1U) << delay;
		EXPECT_EQ(steps.front().time, time) << delay;
	}
	expectRefused(R"(<announce message="hi" />)", "announce", "[Raids] 'delay' tag missing");
}

TEST_F(RaidReaderTest, IgnoresUnknownElementsAndTheCaseOfTheKnownOnes) {
	const auto steps = readFile(R"(<unknown /><Announce delay="1000" type="event" message="hi" />text)");
	ASSERT_EQ(steps.size(), 1U);
	EXPECT_TRUE(std::holds_alternative<RaidAnnouncement>(steps.front().action));
}

TEST_F(RaidReaderTest, ReadsTheTypeOfAnAnnouncement) {
	const std::vector<std::pair<std::string, MessageClasses>> cases {
		{ "warning", MESSAGE_GAME_HIGHLIGHT },
		{ "event", MESSAGE_EVENT_ADVANCE },
		{ "Event", MESSAGE_EVENT_ADVANCE },
		{ "default", MESSAGE_EVENT_ADVANCE },
		{ "description", MESSAGE_LOOK },
		{ "smallstatus", MESSAGE_FAILURE },
		{ "REDCONSOLE", MESSAGE_GAMEMASTER_CONSOLE },
	};
	for (const auto &[type, expected] : cases) {
		const auto steps = readFile(fmt::format(R"(<announce delay="1000" type="{}" message="hi" />)", type));
		ASSERT_EQ(steps.size(), 1U) << type;
		EXPECT_EQ(std::get<RaidAnnouncement>(steps.front().action).type, expected) << type;
	}
	EXPECT_FALSE(hasLog("warning", "[Raids] Unknown type tag missing for announce event, using default: 19"));
	EXPECT_FALSE(hasLog("warning", "[Raids] 'type' tag missing for announce event, using default: 19"));
}

TEST_F(RaidReaderTest, AnAnnouncementWithoutAKnownTypeUsesTheDefaultOne) {
	const auto steps = readFile(R"(<announce delay="1000" type="other" message="a" /><announce delay="1000" message="b" />)");
	ASSERT_EQ(steps.size(), 2U);
	for (const auto &step : steps) {
		EXPECT_EQ(std::get<RaidAnnouncement>(step.action).type, MESSAGE_EVENT_ADVANCE);
	}
	EXPECT_TRUE(hasLog("warning", "[Raids] Unknown type tag missing for announce event, using default: 19"));
	EXPECT_TRUE(hasLog("warning", "[Raids] 'type' tag missing for announce event, using default: 19"));

	expectRefused(R"(<announce delay="1000" type="event" />)", "announce", "[Raids] 'message' tag missing for announce event");
}

TEST_F(RaidReaderTest, ReadsASingleMonster) {
	const auto steps = readFile(R"(<singlespawn delay="1000" name="Orc" x="100" y="200" z="7" />)");
	ASSERT_EQ(steps.size(), 1U);
	const auto &spawn = std::get<RaidMonster>(steps.front().action);
	EXPECT_EQ(spawn.name, "Orc");
	EXPECT_EQ(spawn.position, Position(100, 200, 7));
}

TEST_F(RaidReaderTest, AWrongCoordinateIsZeroAndTheFloorKeepsEightBits) {
	const auto steps = readFile(R"(<singlespawn delay="1000" name="Orc" x="100a" y="70000" z="263" />)");
	ASSERT_EQ(steps.size(), 1U);
	EXPECT_EQ(std::get<RaidMonster>(steps.front().action).position, Position(0, 0, 7));
}

TEST_F(RaidReaderTest, ASingleMonsterNeedsItsAttributes) {
	std::string attributes = "delay=\"1000\"";
	for (const std::string name : { "name", "x", "y", "z" }) {
		expectRefused(fmt::format("<singlespawn {} />", attributes), "singlespawn", fmt::format("[Raids] '{}' tag missing for singlespawn event", name));
		attributes += fmt::format(" {}=\"1\"", name);
	}
	EXPECT_EQ(readFile(fmt::format("<singlespawn {} />", attributes)).size(), 1U);
}

TEST_F(RaidReaderTest, ReadsAnAreaWithCorners) {
	const auto area = readArea(R"(fromx="110" fromy="20" fromz="8" tox="100" toy="30" toz="7")");
	ASSERT_TRUE(area.has_value());
	// The corners stay as they are, also when they are not in order.
	EXPECT_EQ(area->from, Position(110, 20, 8));
	EXPECT_EQ(area->to, Position(100, 30, 7));
	EXPECT_TRUE(area->groups.empty());
}

TEST_F(RaidReaderTest, ReadsAnAreaWithRadius) {
	struct Case {
		int32_t radius;
		Position from;
		Position to;
	};
	const std::vector<Case> cases {
		{ 0, { 100, 65500, 7 }, { 100, 65500, 7 } },
		{ 5, { 95, 65495, 7 }, { 105, 65505, 7 } },
		// Each corner stops at the border of the map.
		{ 200, { 0, 65300, 7 }, { 300, 65535, 7 } },
		{ std::numeric_limits<int32_t>::max(), { 0, 0, 7 }, { 65535, 65535, 7 } },
		// A negative radius only swaps the corners.
		{ -200, { 300, 65535, 7 }, { 0, 65300, 7 } },
		{ std::numeric_limits<int32_t>::min(), { 65535, 65535, 7 }, { 0, 0, 7 } },
	};
	for (const auto &[radius, from, to] : cases) {
		// The other form is ignored when there is a radius.
		const auto area = readArea(fmt::format(R"(radius="{}" centerx="100" centery="65500" centerz="7" fromx="1")", radius));
		ASSERT_TRUE(area.has_value()) << radius;
		EXPECT_EQ(area->from, from) << radius;
		EXPECT_EQ(area->to, to) << radius;
	}
}

TEST_F(RaidReaderTest, AnAreaNeedsItsAttributes) {
	const std::vector<std::pair<std::string, std::vector<std::string>>> forms {
		{ "radius=\"1\"", { "centerx", "centery", "centerz" } },
		{ "", { "fromx", "fromy", "fromz", "tox", "toy", "toz" } },
	};
	for (const auto &[start, names] : forms) {
		std::string attributes = start;
		for (const auto &name : names) {
			expectRefused(fmt::format("<areaspawn delay=\"1000\" {} />", attributes), "areaspawn", fmt::format("[Raids] '{}' tag missing for areaspawn event", name));
			attributes += fmt::format(" {}=\"1\"", name);
		}
		EXPECT_TRUE(readArea(attributes).has_value()) << attributes;
	}
}

TEST_F(RaidReaderTest, ReadsTheAmountsOfAnArea) {
	const auto area = readArea(R"(radius="1" centerx="100" centery="100" centerz="7")", R"(
		<monster name="Amount" amount="3" />
		<monster name="Range" minamount="1" maxamount="4" amount="9" />
		<other name="OnlyMin" minamount="5" />
		<monster name="OnlyMax" maxamount="5" />
		<monster name="Zero" amount="0" />
		<monster name="TooMany" amount="4294967295" />
	)");
	ASSERT_TRUE(area.has_value());

	std::vector<std::string> groups;
	for (const auto &group : area->groups) {
		groups.push_back(fmt::format("{} {} {}", group.name, group.minAmount, group.maxAmount));
	}
	EXPECT_EQ(groups, std::vector<std::string>({ "Amount 3 3", "Range 1 4", "OnlyMin 5 0", "OnlyMax 0 5", "Zero 0 0", "TooMany -1 -1" }));
}

TEST_F(RaidReaderTest, OneWrongMonsterLeavesOutTheWholeArea) {
	const std::string start = R"(<areaspawn delay="1000" radius="1" centerx="100" centery="100" centerz="7"><monster name="Orc" amount="1" />)";
	const std::string end = "</areaspawn>";
	expectRefused(start + R"(<monster amount="1" />)" + end, "areaspawn", "[Raids] 'name' tag missing for monster node");
	expectRefused(start + R"(<monster name="Orc" />)" + end, "areaspawn", "[Raids] 'amount' tag missing for monster node");
	EXPECT_EQ(readFile(start + end).size(), 1U);
}

TEST_F(RaidReaderTest, LoadsTheFunctionOfAScript) {
	writeScript("test.lua", "function onRaid() return true end");
	const auto steps = readFile(R"(<script delay="1000" script="test.lua" /><script delay="1000" script="test.lua" />)");
	ASSERT_EQ(steps.size(), 2U);
	const auto &first = std::get<RaidScript>(steps[0].action);
	const auto &second = std::get<RaidScript>(steps[1].action);
	EXPECT_EQ(first.name, "test.lua");
	EXPECT_NE(first.callback, second.callback);
}

TEST_F(RaidReaderTest, LeavesOutAScriptThatDoesNotLoad) {
	const auto file = getRaidsDirectory() + "scripts/test.lua";
	const std::string step = R"(<script delay="1000" script="test.lua" />)";
	expectRefused(R"(<script delay="1000" />)", "script", "[Raids] No script file found for raid");

	expectRefused(step, "script", "[Raids] can not load raid script: test.lua");
	EXPECT_TRUE(hasLog("warning", "[Raids] Can not load script: " + file));

	writeScript("test.lua", "function onOther() end");
	expectRefused(step, "script", "[Raids] can not load raid script: test.lua");
	EXPECT_TRUE(hasLog("warning", "[Raids] Event onRaid not found " + file));
}
