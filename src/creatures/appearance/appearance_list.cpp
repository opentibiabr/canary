/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/appearance/appearance_list.hpp"

#include "config/configmanager.hpp"
#include "game/game.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <pugixml.hpp>
#endif

bool AppearanceList::readFile(pugi::xml_document &document, const std::string &fileName, const std::string &caller) {
	const auto path = g_configManager().getString(CORE_DIRECTORY) + "/XML/" + fileName;
	const auto result = document.load_file(path.c_str());
	if (!result) {
		printXMLError(caller, path, result);
	}
	return static_cast<bool>(result);
}

bool AppearanceList::isUnsafeLookType(uint16_t lookType) {
	return g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS) && lookType != 0 && !g_game().isLookTypeRegistered(lookType);
}
