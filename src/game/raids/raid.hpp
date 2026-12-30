/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/movement/position.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <string>
	#include <variant>
	#include <vector>
#endif

enum MessageClasses : uint8_t;

// A text for every player.
struct RaidAnnouncement {
	std::string text;
	MessageClasses type {};
};

// One monster in an exact place.
struct RaidMonster {
	std::string name;
	Position position;
};

struct RaidMonsterGroup {
	std::string name;
	// The number of monsters is drawn between these two, in any order. A negative number means none.
	int32_t minAmount = 0;
	int32_t maxAmount = 0;
};

// Groups of monsters, each monster in a random place between two corners. The corners can be in any order.
struct RaidArea {
	Position from;
	Position to;
	std::vector<RaidMonsterGroup> groups {};
};

struct RaidScript {
	std::string name;
	// The function in the script interface of the raids.
	int32_t callback = 0;
};

using RaidAction = std::variant<RaidAnnouncement, RaidMonster, RaidArea, RaidScript>;

struct RaidStep {
	// In milliseconds after the start of the raid.
	uint32_t time = 0;
	RaidAction action;
};

// The first step waits at least this, and so does each step after the one before it.
inline constexpr uint32_t minRaidStepWait = 1000;

// What the files say about one raid. It does not change after it is read.
struct Raid {
	std::string name;
	// In seconds and never 0. On average, the raid is chosen once in this time.
	uint32_t interval = 0;
	// How long after the end of the last raid this one can be chosen, in milliseconds.
	uint32_t margin = 0;
	// Without it, the raid leaves the list when the periodic check chooses it.
	bool repeats = false;
	// By time. Steps with the same time are in the order of the file.
	std::vector<RaidStep> steps {};
};
