/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/raids/raid_markers.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstddef>
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <optional>
	#include <string>
	#include <vector>
#endif

class LuaScriptInterface;

struct Raid;

enum ReturnValue : uint16_t;

// Owns the raids of the XML files. Once per minute it draws if one of them starts, and only one runs at a time.
//
// A step of a raid can run scripts, and a script can load the raids again or start another one. For this reason each run has
// its own number, and what is scheduled keeps only that number.
class Raids {
public:
	Raids();
	~Raids();

	Raids(const Raids &) = delete;
	Raids &operator=(const Raids &) = delete;

	// False only when raids.xml cannot be read. It does nothing when the raids are loaded or disabled.
	bool loadFromXml();
	// Starts the periodic check. False when the raids are not loaded or disabled, or when it already started.
	bool startup();
	// Stops everything and forgets the raids. The monsters that are in the game stay, with their marks.
	void clear();
	// The periodic check needs to be started again after this.
	bool reload();

	// Starts the raid with this name, in upper or lower case, without looking at its interval, its margin or the periodic check.
	[[nodiscard]] ReturnValue startRaid(const std::string &name);

	// The marks do not depend on the raids of the files, so scripts can use them too. See RaidMarkers.
	bool addMapMarker(const std::shared_ptr<Monster> &monster, const Position &position) {
		return m_markers.add(monster, position);
	}
	void removeMapMarker(uint32_t monsterId) {
		m_markers.remove(monsterId);
	}
	[[nodiscard]] const std::map<Position, uint32_t> &getMapMarkers() const {
		return m_markers.getPositions();
	}

private:
	// The raid that is running.
	struct Run {
		// Keeps the raid when it leaves the list.
		std::shared_ptr<const Raid> raid;
		// Never the same again, not even after a reload.
		uint64_t number = 0;
		size_t step = 0;
		// The scheduled call of the step, or 0 while the step runs.
		uint64_t eventId = 0;
	};

	[[nodiscard]] bool scheduleCheck();
	void check();
	void startDrawnRaid();

	void begin(std::shared_ptr<const Raid> raid);
	[[nodiscard]] bool scheduleStep(uint32_t wait);
	void performStep(uint64_t runNumber);
	// Goes to the next step, or ends the raid when there is none.
	void advance();
	void finish();
	[[nodiscard]] bool isRunning(uint64_t runNumber) const;

	std::vector<std::shared_ptr<const Raid>> m_raids;
	std::optional<Run> m_run;
	uint64_t m_lastRunNumber = 0;
	// The margin of every raid counts from here.
	uint64_t m_lastRaidEnd = 0;
	uint64_t m_checkEventId = 0;
	// Tells a load that the raids were cleared while it was reading.
	uint64_t m_clearCount = 0;
	bool m_isLoaded = false;
	bool m_isStarted = false;
	std::unique_ptr<LuaScriptInterface> m_lua;
	RaidMarkers m_markers;
};
