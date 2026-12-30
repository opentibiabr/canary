/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "raids_test_fixture.hpp"

// Each raid here has a second step, so it still runs after the first one if this one lets it go on.
class RaidStepTest : public RaidsTest {
protected:
	void runFirstStep(const std::string &step) const {
		loadSteps(step + R"(<announce delay="2000" type="event" message="end" />)");
		ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);
		EXPECT_EQ(runStep(), 1000U);
	}

	static void registerMonster(const std::string &name) {
		const auto type = std::make_shared<MonsterType>(name);
		type->name = name;
		ASSERT_TRUE(g_monsters().tryAddMonsterType(name, type));
	}

	static std::shared_ptr<Tile> createFloor(const Position &position) {
		const auto tile = g_game().map.getOrCreateTile(position, true);
		tile->setGround(std::make_shared<Item>(0));
		return tile;
	}
};

TEST_F(RaidStepTest, ASingleMonsterAppearsWithItsMark) {
	registerMonster("Test Orc");
	const Position position(1000, 1000, 7);
	const auto tile = createFloor(position);

	runFirstStep(R"(<singlespawn delay="1000" name="Test Orc" x="1000" y="1000" z="7" />)");
	const auto creature = tile->getTopCreature();
	ASSERT_NE(creature, nullptr);
	EXPECT_EQ(creature->getName(), "Test Orc");
	EXPECT_EQ(g_game().raids.getMapMarkers().size(), 1U);
	EXPECT_TRUE(g_game().raids.getMapMarkers().contains(position));
	EXPECT_TRUE(isRunning());
}

TEST_F(RaidStepTest, ASingleMonsterWithoutTileEndsTheRaid) {
	registerMonster("Test Orc");
	runFirstStep(R"(<singlespawn delay="1000" name="Test Orc" x="1000" y="1000" z="7" />)");
	EXPECT_TRUE(hasLog("error", "[Raids] Cant create monster Test Orc"));
	EXPECT_FALSE(isRunning());
}

TEST_F(RaidStepTest, TheMonstersOfAnAreaShareOneMark) {
	registerMonster("Test Orc");
	registerMonster("Test Troll");
	// Enough tiles for each monster to find a free one.
	for (uint16_t x = 1000; x < 1010; ++x) {
		for (uint16_t y = 1000; y < 1010; ++y) {
			createFloor(Position(x, y, 7));
		}
	}

	runFirstStep(R"(
		<areaspawn delay="1000" fromx="1009" fromy="1000" fromz="7" tox="1000" toy="1009" toz="7">
			<monster name="Test Orc" amount="2" /><monster name="Test Troll" amount="1" />
		</areaspawn>
	)");
	EXPECT_EQ(g_game().getMonsters().size(), 3U);
	const auto &markers = g_game().raids.getMapMarkers();
	ASSERT_EQ(markers.size(), 1U);
	EXPECT_EQ(markers.begin()->second, 3U);
	EXPECT_TRUE(isRunning());
}

TEST_F(RaidStepTest, AnAreaPutsOnlyOneMonsterInEachTile) {
	registerMonster("Test Orc");
	createFloor(Position(1000, 1000, 7));
	runFirstStep(R"(
		<areaspawn delay="1000" radius="0" centerx="1000" centery="1000" centerz="7"><monster name="Test Orc" amount="3" /></areaspawn>
	)");
	EXPECT_EQ(g_game().getMonsters().size(), 1U);
	EXPECT_TRUE(isRunning());
}

TEST_F(RaidStepTest, AnAreaWithoutTilesDoesNotEndTheRaid) {
	registerMonster("Test Orc");
	runFirstStep(R"(
		<areaspawn delay="1000" radius="5" centerx="1000" centery="1000" centerz="7"><monster name="Test Orc" amount="3" /></areaspawn>
	)");
	EXPECT_TRUE(g_game().getMonsters().empty());
	EXPECT_TRUE(isRunning());
}

TEST_F(RaidStepTest, AnUnknownMonsterEndsTheRaidOnlyWhenOneIsNeeded) {
	const auto runAmount = [this](const std::string &amount) {
		runFirstStep(R"(<areaspawn delay="1000" radius="1" centerx="1000" centery="1000" centerz="7"><monster name="Nobody" amount=")" + amount + R"(" /></areaspawn>)");
	};

	// The second number is above the limit and means no monsters.
	for (const std::string amount : { "0", "4294967295" }) {
		runAmount(amount);
		EXPECT_TRUE(isRunning()) << amount;
		g_game().raids.clear();
	}
	EXPECT_FALSE(hasLog("error", "[Raids] Can't create monster Nobody"));

	runAmount("1");
	EXPECT_TRUE(hasLog("error", "[Raids] Can't create monster Nobody"));
	EXPECT_FALSE(isRunning());
}

TEST_F(RaidStepTest, TheAnswerOfAScriptDecidesIfTheRaidGoesOn) {
	const std::vector<std::pair<std::string, bool>> cases {
		{ "return true", true },
		{ "return 0", true },
		{ "return false", false },
		{ "return nil", false },
		{ "", false },
		{ "error('broken')", false },
	};
	const auto freeIndex = Lua::scriptEnvIndex;
	for (const auto &[answer, goesOn] : cases) {
		writeScript("test.lua", "function onRaid(...) count = select('#', ...) " + answer + " end");
		runFirstStep(R"(<script delay="1000" script="test.lua" />)");
		EXPECT_EQ(takeLuaText("count"), "0") << answer;
		EXPECT_EQ(isRunning(), goesOn) << answer;
		EXPECT_EQ(Lua::scriptEnvIndex, freeIndex) << answer;
		g_game().raids.clear();
	}
}

TEST_F(RaidStepTest, TooManyNestedScriptsEndTheRaid) {
	writeScript("test.lua", "function onRaid() return true end");
	loadSteps(R"(<script delay="1000" script="test.lua" /><announce delay="2000" type="event" message="end" />)");
	ASSERT_EQ(g_game().raids.startRaid("Test"), RETURNVALUE_NOERROR);

	const auto previousIndex = std::exchange(Lua::scriptEnvIndex, 15);
	EXPECT_TRUE(runStep());
	Lua::scriptEnvIndex = previousIndex;
	EXPECT_TRUE(hasLog("error", "[Raids] Script with name test.lua Call stack overflow. Too many lua script calls being nested."));
	EXPECT_FALSE(isRunning());
}
