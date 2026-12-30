/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/raids/raids.hpp"

#include "config/configmanager.hpp"
#include "game/game.hpp"
#include "game/raids/raid.hpp"
#include "game/raids/raid_reader.hpp"
#include "game/raids/raid_step.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "items/items_definitions.hpp"
#include "lua/scripts/luascript.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <utility>
#endif

namespace {
	constexpr uint32_t checkInterval = 60 * 1000;

	[[nodiscard]] bool areDisabled() {
		return g_configManager().getBoolean(DISABLE_LEGACY_RAIDS);
	}

	[[nodiscard]] uint64_t getNow() {
		return static_cast<uint64_t>(OTSYS_TIME());
	}

	// With one check per minute, a raid with an interval of N minutes has one chance in N.
	[[nodiscard]] bool isDrawn(const Raid &raid) {
		constexpr int32_t highestDraw = 10'000'000;
		constexpr uint64_t secondsBetweenChecks = checkInterval / 1000;
		const auto chance = highestDraw * secondsBetweenChecks / raid.interval;
		return chance >= static_cast<uint64_t>(uniform_random(0, highestDraw));
	}

	// A gap of 2^31 milliseconds or more becomes negative, and then the next step does not wait for it.
	[[nodiscard]] uint32_t getWaitBetween(const RaidStep &current, const RaidStep &next) {
		const auto gap = static_cast<int32_t>(next.time - current.time);
		return static_cast<uint32_t>(std::max(static_cast<int32_t>(minRaidStepWait), gap));
	}

	void cancel(uint64_t &eventId) {
		if (eventId != 0) {
			g_dispatcher().stopEvent(std::exchange(eventId, 0));
		}
	}
}

Raids::Raids() :
	m_lua(std::make_unique<LuaScriptInterface>("Raid Interface")) {
	m_lua->initState();
}

Raids::~Raids() = default;

bool Raids::loadFromXml() {
	if (m_isLoaded || areDisabled()) {
		return true;
	}

	const auto clearCount = m_clearCount;
	auto raids = readRaids(g_configManager().getString(DATA_DIRECTORY) + "/raids/", *m_lua);
	// A script loaded the raids again while it was read, and this replaced the functions of the scripts. Only the result of that
	// load is right.
	if (m_clearCount != clearCount) {
		return m_isLoaded;
	}
	if (!raids) {
		return false;
	}

	m_raids.reserve(raids->size());
	for (auto &raid : *raids) {
		m_raids.push_back(std::make_shared<const Raid>(std::move(raid)));
	}
	m_isLoaded = true;
	return true;
}

bool Raids::startup() {
	if (!m_isLoaded || m_isStarted || areDisabled()) {
		return false;
	}

	m_lastRaidEnd = getNow();
	m_isStarted = scheduleCheck();
	if (!m_isStarted) {
		g_logger().warn("[Raids] Failed to schedule raid checks");
	}
	return m_isStarted;
}

void Raids::clear() {
	cancel(m_checkEventId);
	if (m_run) {
		cancel(m_run->eventId);
	}

	m_run.reset();
	m_raids.clear();
	m_isLoaded = false;
	m_isStarted = false;
	m_lastRaidEnd = 0;
	++m_clearCount;
	// The same interface stays, because one of its functions can be running now.
	m_lua->reInitState();
}

bool Raids::reload() {
	clear();
	return loadFromXml();
}

bool Raids::scheduleCheck() {
	m_checkEventId = g_dispatcher().scheduleEvent(
		checkInterval, [] { g_game().raids.check(); }, "Raids::checkRaids", DispatcherLane::Maintenance
	);
	return m_checkEventId != 0;
}

void Raids::check() {
	m_checkEventId = 0;
	if (areDisabled()) {
		return;
	}

	if (!m_run) {
		startDrawnRaid();
	}
	if (!scheduleCheck()) {
		g_logger().warn("[Raids] Failed to reschedule raid checks");
	}
}

void Raids::startDrawnRaid() {
	// Every raid that can start now is drawn, in the order of the file, until one wins.
	const auto now = getNow();
	const auto drawn = std::ranges::find_if(m_raids, [this, now](const auto &raid) {
		return now >= m_lastRaidEnd + raid->margin && isDrawn(*raid);
	});
	if (drawn == m_raids.end()) {
		return;
	}

	auto raid = *drawn;
	if (!raid->repeats) {
		m_raids.erase(drawn);
	}
	begin(std::move(raid));
}

ReturnValue Raids::startRaid(const std::string &name) {
	const auto raid = std::ranges::find_if(m_raids, [&name](const auto &candidate) {
		return strcasecmp(candidate->name.c_str(), name.c_str()) == 0;
	});
	if (raid == m_raids.end()) {
		return RETURNVALUE_NOSUCHRAIDEXISTS;
	}
	if (m_run) {
		return RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING;
	}

	begin(*raid);
	return RETURNVALUE_NOERROR;
}

void Raids::begin(std::shared_ptr<const Raid> raid) {
	m_run = Run { .raid = std::move(raid), .number = ++m_lastRunNumber };

	const auto &started = *m_run->raid;
	if (started.steps.empty()) {
		g_logger().warn("[Raids] Raid {} has no events", started.name);
		finish();
		return;
	}
	if (!scheduleStep(started.steps.front().time)) {
		g_logger().warn("[Raids] Failed to schedule the first event for raid {}", started.name);
		finish();
	}
}

bool Raids::scheduleStep(uint32_t wait) {
	m_run->eventId = g_dispatcher().scheduleEvent(
		wait, [runNumber = m_run->number] { g_game().raids.performStep(runNumber); }, "Raid::executeRaidEvent", DispatcherLane::Maintenance
	);
	return m_run->eventId != 0;
}

bool Raids::isRunning(uint64_t runNumber) const {
	return m_run && m_run->number == runNumber;
}

void Raids::performStep(uint64_t runNumber) {
	if (!isRunning(runNumber)) {
		return;
	}

	// The call already left the dispatcher, so there is nothing to cancel if the step loads the raids again.
	m_run->eventId = 0;
	// The step stays alive until the end of this function, also when this run ends inside it.
	const auto raid = m_run->raid;
	const bool canContinue = performRaidStep(raid->steps[m_run->step], *m_lua, m_markers);
	if (!isRunning(runNumber)) {
		return;
	}

	if (canContinue) {
		advance();
	} else {
		finish();
	}
}

void Raids::advance() {
	const auto &steps = m_run->raid->steps;
	const auto &current = steps[m_run->step];
	if (++m_run->step == steps.size()) {
		finish();
		return;
	}

	if (!scheduleStep(getWaitBetween(current, steps[m_run->step]))) {
		g_logger().warn("[Raids] Failed to schedule the next event for raid {}", m_run->raid->name);
		finish();
	}
}

void Raids::finish() {
	m_run.reset();
	m_lastRaidEnd = getNow();
}
