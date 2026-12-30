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
	constexpr Position markPosition { 100, 100, 7 };
	constexpr Position otherPosition { 200, 200, 7 };
}

TEST_F(RaidsTest, MonstersShareTheMarkOfAPosition) {
	auto &raids = g_game().raids;
	const auto first = createMonsterInGame();
	const auto second = createMonsterInGame();

	EXPECT_TRUE(raids.addMapMarker(first, markPosition));
	EXPECT_TRUE(raids.addMapMarker(second, markPosition));
	ASSERT_EQ(raids.getMapMarkers().size(), 1U);
	EXPECT_EQ(raids.getMapMarkers().at(markPosition), 2U);

	raids.removeMapMarker(first->getID());
	ASSERT_EQ(raids.getMapMarkers().size(), 1U);
	EXPECT_EQ(raids.getMapMarkers().at(markPosition), 1U);

	raids.removeMapMarker(second->getID());
	EXPECT_TRUE(raids.getMapMarkers().empty());
}

TEST_F(RaidsTest, AMonsterHasOnlyItsFirstMark) {
	auto &raids = g_game().raids;
	const auto monster = createMonsterInGame();
	EXPECT_TRUE(raids.addMapMarker(monster, markPosition));
	EXPECT_FALSE(raids.addMapMarker(monster, otherPosition));
	EXPECT_FALSE(raids.getMapMarkers().contains(otherPosition));

	raids.removeMapMarker(monster->getID());
	EXPECT_TRUE(raids.addMapMarker(monster, otherPosition));
}

TEST_F(RaidsTest, OnlyAMonsterInTheGameHasAMark) {
	auto &raids = g_game().raids;
	EXPECT_FALSE(raids.addMapMarker(nullptr, markPosition));

	const auto outside = std::make_shared<Monster>(std::make_shared<MonsterType>("Outside"));
	outside->setID();
	EXPECT_FALSE(raids.addMapMarker(outside, markPosition));

	const auto removed = createMonsterInGame();
	removed->setRemoved();
	EXPECT_FALSE(raids.addMapMarker(removed, markPosition));
	EXPECT_TRUE(raids.getMapMarkers().empty());
}

TEST_F(RaidsTest, RemovingAnUnknownCreatureChangesNothing) {
	auto &raids = g_game().raids;
	raids.removeMapMarker(1);
	EXPECT_TRUE(raids.getMapMarkers().empty());

	const auto monster = createMonsterInGame();
	ASSERT_TRUE(raids.addMapMarker(monster, markPosition));
	raids.removeMapMarker(monster->getID() + 1);
	EXPECT_EQ(raids.getMapMarkers().size(), 1U);
}

TEST_F(RaidsTest, TheMarksAreOrderedByFloorAndStayAfterClear) {
	auto &raids = g_game().raids;
	const std::vector<Position> ordered { { 9, 9, 6 }, { 5, 1, 7 }, { 1, 2, 7 }, { 2, 2, 7 } };
	for (auto position = ordered.rbegin(); position != ordered.rend(); ++position) {
		ASSERT_TRUE(raids.addMapMarker(createMonsterInGame(), *position));
	}

	raids.clear();
	std::vector<Position> positions;
	for (const auto &[position, count] : raids.getMapMarkers()) {
		positions.push_back(position);
	}
	EXPECT_EQ(positions, ordered);
}

TEST_F(RaidsTest, TheNumberOfMarkedMonstersHasALimit) {
	auto &raids = g_game().raids;
	constexpr int limit = 4096;
	const auto first = createMonsterInGame();
	ASSERT_TRUE(raids.addMapMarker(first, markPosition));
	for (int count = 1; count < limit; ++count) {
		ASSERT_TRUE(raids.addMapMarker(createMonsterInGame(), markPosition));
	}

	const auto last = createMonsterInGame();
	EXPECT_FALSE(raids.addMapMarker(last, markPosition));
	raids.removeMapMarker(first->getID());
	EXPECT_TRUE(raids.addMapMarker(last, markPosition));
}
