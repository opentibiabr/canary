/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2023 OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/movement/position.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <set>
	#include <sstream>
	#include <string>
	#include <vector>
	#include <gtest/gtest.h>
#endif

struct GetDirectionToTestCase {
	Position from;
	Position to;
	Direction expected;
	Direction expectedForExactDiagonal;
	std::string description;
};

class GetDirectionToTest : public ::testing::TestWithParam<GetDirectionToTestCase> { };

TEST_P(GetDirectionToTest, ReturnsExpectedDirections) {
	const auto &testCase = GetParam();
	SCOPED_TRACE(testCase.description);

	auto result = getDirectionTo(testCase.from, testCase.to);
	EXPECT_EQ(testCase.expectedForExactDiagonal, result);

	result = getDirectionTo(testCase.from, testCase.to, false);
	EXPECT_EQ(testCase.expected, result);
}

static const std::vector<GetDirectionToTestCase> kGetDirectionToTestCases {
	{ Position {}, Position {}, DIRECTION_NONE, DIRECTION_NONE, "origin" },
	{ Position { 0, 0, 0 }, Position { 0, 0, 0 }, DIRECTION_NONE, DIRECTION_NONE, "zero" },
	{ Position { 100, 100, 100 }, Position { 100, 100, 100 }, DIRECTION_NONE, DIRECTION_NONE, "same coords" },
	{ Position { 125, 1123, 5 }, Position { 125, 1153, 5 }, DIRECTION_SOUTH, DIRECTION_SOUTH, "south" },
	{ Position { 5555, 3212, 15 }, Position { 5555, 3211, 15 }, DIRECTION_NORTH, DIRECTION_NORTH, "north" },
	{ Position { 32132, 65000, 11 }, Position { 31512, 65000, 11 }, DIRECTION_WEST, DIRECTION_WEST, "west" },
	{ Position { 5123, 6554, 7 }, Position { 40000, 6554, 7 }, DIRECTION_EAST, DIRECTION_EAST, "east" },
	{ Position { 25200, 33173, 8 }, Position { 5200, 13173, 7 }, DIRECTION_NORTHWEST, DIRECTION_NORTHWEST, "northwest far" },
	{ Position { 22137, 6, 9 }, Position { 22141, 2, 15 }, DIRECTION_NORTHEAST, DIRECTION_NORTHEAST, "northeast far" },
	{ Position { 32011, 2197, 1 }, Position { 32135, 2321, 13 }, DIRECTION_SOUTHEAST, DIRECTION_SOUTHEAST, "southeast far" },
	{ Position { 13121, 5213, 5 }, Position { 5213, 13121, 5 }, DIRECTION_SOUTHWEST, DIRECTION_SOUTHWEST, "southwest far" },
	{ Position { 123, 122, 0 }, Position { 0, 0, 0 }, DIRECTION_NORTHWEST, DIRECTION_WEST, "northwest bias west" },
	{ Position { 122, 123, 0 }, Position { 0, 0, 0 }, DIRECTION_NORTHWEST, DIRECTION_NORTH, "northwest bias north" },
	{ Position { 0, 122, 0 }, Position { 123, 0, 0 }, DIRECTION_NORTHEAST, DIRECTION_EAST, "northeast bias east" },
	{ Position { 0, 123, 0 }, Position { 122, 0, 0 }, DIRECTION_NORTHEAST, DIRECTION_NORTH, "northeast bias north" },
	{ Position { 0, 0, 0 }, Position { 123, 122, 0 }, DIRECTION_SOUTHEAST, DIRECTION_EAST, "southeast bias east" },
	{ Position { 0, 0, 0 }, Position { 122, 123, 0 }, DIRECTION_SOUTHEAST, DIRECTION_SOUTH, "southeast bias south" },
	{ Position { 123, 0, 0 }, Position { 0, 122, 0 }, DIRECTION_SOUTHWEST, DIRECTION_WEST, "southwest bias west" },
	{ Position { 122, 0, 0 }, Position { 0, 123, 0 }, DIRECTION_SOUTHWEST, DIRECTION_SOUTH, "southwest bias south" },
};

INSTANTIATE_TEST_SUITE_P(
	GetDirectionTo,
	GetDirectionToTest,
	::testing::ValuesIn(kGetDirectionToTestCases),
	[](const ::testing::TestParamInfo<GetDirectionToTest::ParamType> &info) {
		return fmt::format("Case{}", info.index);
	}
);

TEST(GetPrimaryDirectionTest, PrefersHorizontalDirectionOnExactDiagonal) {
	const Position origin { 100, 100, 7 };

	EXPECT_EQ(DIRECTION_NONE, getPrimaryDirection(origin, origin));
	EXPECT_EQ(DIRECTION_NORTHEAST, getDirectionTo(origin, Position { 101, 99, 7 }));
	EXPECT_EQ(DIRECTION_EAST, getPrimaryDirection(origin, Position { 101, 99, 7 }));
	EXPECT_EQ(DIRECTION_SOUTHEAST, getDirectionTo(origin, Position { 101, 101, 7 }));
	EXPECT_EQ(DIRECTION_EAST, getPrimaryDirection(origin, Position { 101, 101, 7 }));
	EXPECT_EQ(DIRECTION_NORTHWEST, getDirectionTo(origin, Position { 99, 99, 7 }));
	EXPECT_EQ(DIRECTION_WEST, getPrimaryDirection(origin, Position { 99, 99, 7 }));
	EXPECT_EQ(DIRECTION_SOUTHWEST, getDirectionTo(origin, Position { 99, 101, 7 }));
	EXPECT_EQ(DIRECTION_WEST, getPrimaryDirection(origin, Position { 99, 101, 7 }));
}

TEST(GetNextPositionTest, MovesOneTileInEachDirection) {
	const Position origin { 100, 100, 7 };

	EXPECT_EQ(Position(100, 99, 7), getNextPosition(DIRECTION_NORTH, origin));
	EXPECT_EQ(Position(101, 100, 7), getNextPosition(DIRECTION_EAST, origin));
	EXPECT_EQ(Position(100, 101, 7), getNextPosition(DIRECTION_SOUTH, origin));
	EXPECT_EQ(Position(99, 100, 7), getNextPosition(DIRECTION_WEST, origin));
	EXPECT_EQ(Position(99, 101, 7), getNextPosition(DIRECTION_SOUTHWEST, origin));
	EXPECT_EQ(Position(101, 101, 7), getNextPosition(DIRECTION_SOUTHEAST, origin));
	EXPECT_EQ(Position(99, 99, 7), getNextPosition(DIRECTION_NORTHWEST, origin));
	EXPECT_EQ(Position(101, 99, 7), getNextPosition(DIRECTION_NORTHEAST, origin));
	EXPECT_EQ(origin, getNextPosition(DIRECTION_NONE, origin));
}

TEST(GetNextPositionTest, WrapsAroundAtTheEdgeOfTheMap) {
	EXPECT_EQ(Position(65535, 65535, 7), getNextPosition(DIRECTION_NORTHWEST, Position { 0, 0, 7 }));
	EXPECT_EQ(Position(0, 0, 7), getNextPosition(DIRECTION_SOUTHEAST, Position { 65535, 65535, 7 }));
}

TEST(PositionTest, GreaterIsFalseForEqualPositions) {
	const Position position { 100, 100, 7 };

	EXPECT_FALSE(position > position);
	EXPECT_FALSE(position < position);
	EXPECT_TRUE(Position(101, 100, 7) > position);
	EXPECT_FALSE(position > Position(101, 100, 7));
}

TEST(PositionTest, MeasuresLongEuclideanDistances) {
	EXPECT_DOUBLE_EQ(5.0, Position::getEuclideanDistance(Position { 100, 100, 7 }, Position { 103, 96, 7 }));
	EXPECT_DOUBLE_EQ(50000.0, Position::getEuclideanDistance(Position { 0, 0, 7 }, Position { 30000, 40000, 7 }));
}

TEST(PositionTest, PicksOnlyTheFourStraightDirectionsAtRandom) {
	std::set<Direction> picked;
	for (int i = 0; i < 1000; ++i) {
		picked.insert(Position::getRandomDirection());
	}

	EXPECT_EQ((std::set<Direction> { DIRECTION_NORTH, DIRECTION_EAST, DIRECTION_SOUTH, DIRECTION_WEST }), picked);
}

TEST(PositionTest, WritesTheNameOfEachDirection) {
	const auto name = [](Direction direction) {
		std::ostringstream stream;
		stream << direction;
		return stream.str();
	};

	EXPECT_EQ("North", name(DIRECTION_NORTH));
	EXPECT_EQ("East", name(DIRECTION_EAST));
	EXPECT_EQ("South", name(DIRECTION_SOUTH));
	EXPECT_EQ("West", name(DIRECTION_WEST));
	EXPECT_EQ("South-West", name(DIRECTION_SOUTHWEST));
	EXPECT_EQ("South-East", name(DIRECTION_SOUTHEAST));
	EXPECT_EQ("North-West", name(DIRECTION_NORTHWEST));
	EXPECT_EQ("North-East", name(DIRECTION_NORTHEAST));
	EXPECT_EQ("", name(DIRECTION_NONE));
}

TEST(GetDirectionTest, ReadsNamesShortNamesAndNumbers) {
	EXPECT_EQ(DIRECTION_EAST, getDirection("east"));
	EXPECT_EQ(DIRECTION_EAST, getDirection("e"));
	EXPECT_EQ(DIRECTION_EAST, getDirection("1"));
	EXPECT_EQ(DIRECTION_SOUTHWEST, getDirection("south-west"));
	EXPECT_EQ(DIRECTION_NORTHEAST, getDirection(std::string("north east")));
	EXPECT_EQ(DIRECTION_NORTH, getDirection("unknown"));
	EXPECT_EQ(DIRECTION_NORTH, getDirection(""));
}
