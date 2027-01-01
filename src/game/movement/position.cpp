/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/movement/position.hpp"

#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cmath>
	#include <string_view>
	#include <utility>
#endif

double Position::getEuclideanDistance(const Position &p1, const Position &p2) {
	// The squares of long distances do not fit in an int32_t.
	const double dx = Position::getDistanceX(p1, p2);
	const double dy = Position::getDistanceY(p1, p2);
	return std::sqrt(dx * dx + dy * dy);
}

Direction Position::getRandomDirection() {
	return static_cast<Direction>(uniform_random(DIRECTION_NORTH, DIRECTION_WEST));
}

Direction getDirection(const std::string &string) {
	Direction direction = DIRECTION_NORTH;

	if (string == "north" || string == "n" || string == "0") {
		direction = DIRECTION_NORTH;
	} else if (string == "east" || string == "e" || string == "1") {
		direction = DIRECTION_EAST;
	} else if (string == "south" || string == "s" || string == "2") {
		direction = DIRECTION_SOUTH;
	} else if (string == "west" || string == "w" || string == "3") {
		direction = DIRECTION_WEST;
	} else if (string == "southwest" || string == "south west" || string == "south-west" || string == "sw" || string == "4") {
		direction = DIRECTION_SOUTHWEST;
	} else if (string == "southeast" || string == "south east" || string == "south-east" || string == "se" || string == "5") {
		direction = DIRECTION_SOUTHEAST;
	} else if (string == "northwest" || string == "north west" || string == "north-west" || string == "nw" || string == "6") {
		direction = DIRECTION_NORTHWEST;
	} else if (string == "northeast" || string == "north east" || string == "north-east" || string == "ne" || string == "7") {
		direction = DIRECTION_NORTHEAST;
	}

	return direction;
}

Position getNextPosition(Direction direction, Position pos) {
	// In the order of the values of Direction.
	static constexpr std::array<std::pair<int8_t, int8_t>, DIRECTION_LAST + 1> offsets { {
		{ 0, -1 },
		{ 1, 0 },
		{ 0, 1 },
		{ -1, 0 },
		{ -1, 1 },
		{ 1, 1 },
		{ -1, -1 },
		{ 1, -1 },
	} };

	if (direction <= DIRECTION_LAST) {
		const auto &[x, y] = offsets[direction];
		pos.x += x;
		pos.y += y;
	}
	return pos;
}

Direction getDirectionTo(const Position &from, const Position &to, bool exactDiagonalOnly /* =true*/) {
	if (from == to) {
		return DIRECTION_NONE;
	}

	const int_fast32_t dx = Position::getOffsetX(from, to);
	const int_fast32_t dy = Position::getOffsetY(from, to);

	if (exactDiagonalOnly) {
		const int_fast32_t absDx = std::abs(dx);
		const int_fast32_t absDy = std::abs(dy);

		/*
		 * Only consider diagonal if dx and dy are equal (exact diagonal).
		 */
		if (absDx > absDy) {
			return dx < 0 ? DIRECTION_EAST : DIRECTION_WEST;
		}
		if (absDx < absDy) {
			return dy > 0 ? DIRECTION_NORTH : DIRECTION_SOUTH;
		}
	}

	if (dx < 0) {
		if (dy < 0) {
			return DIRECTION_SOUTHEAST;
		}
		if (dy > 0) {
			return DIRECTION_NORTHEAST;
		}
		return DIRECTION_EAST;
	}

	if (dx > 0) {
		if (dy < 0) {
			return DIRECTION_SOUTHWEST;
		}
		if (dy > 0) {
			return DIRECTION_NORTHWEST;
		}
		return DIRECTION_WEST;
	}

	return dy > 0 ? DIRECTION_NORTH : DIRECTION_SOUTH;
}

Direction getPrimaryDirection(const Position &from, const Position &to) {
	if (from == to) {
		return DIRECTION_NONE;
	}

	int dx = to.x - from.x;
	int dy = to.y - from.y;

	// Determine whether horizontal or vertical movement is dominant
	if (std::abs(dx) >= std::abs(dy)) {
		return (dx > 0) ? DIRECTION_EAST : DIRECTION_WEST;
	}
	return (dy > 0) ? DIRECTION_SOUTH : DIRECTION_NORTH;
}

std::ostream &operator<<(std::ostream &os, const Position &pos) {
	return os << pos.toString();
}

std::ostream &operator<<(std::ostream &os, const Direction &dir) {
	// In the order of the values of Direction.
	static constexpr std::array<std::string_view, DIRECTION_LAST + 1> names {
		"North", "East", "South", "West", "South-West", "South-East", "North-West", "North-East"
	};

	return dir <= DIRECTION_LAST ? os << names[dir] : os;
}
