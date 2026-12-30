/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <optional>
	#include <string>
	#include <vector>
#endif

class LuaScriptInterface;

struct Raid;

// Reads raids.xml and the files that it names, all inside this directory. A raid or a step that is wrong is left out with a
// log. The scripts are loaded in the interface, and this runs the code outside their functions.
//
// Nothing when raids.xml itself cannot be read.
[[nodiscard]] std::optional<std::vector<Raid>> readRaids(const std::string &directory, LuaScriptInterface &lua);
