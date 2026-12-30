/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

class LuaScriptInterface;
class RaidMarkers;

struct RaidStep;

// Does what the step says. False when the raid must end here.
//
// A monster or a script can load the raids again before this returns, so the caller keeps the step alive.
[[nodiscard]] bool performRaidStep(const RaidStep &step, LuaScriptInterface &lua, RaidMarkers &markers);
