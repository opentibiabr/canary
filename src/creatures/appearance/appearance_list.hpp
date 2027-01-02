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
	#include <algorithm>
	#include <cstdint>
	#include <cstring>
	#include <memory>
	#include <string>
	#include <vector>

	#include "utils/definitions.hpp"
#endif

namespace pugi {
	class xml_document;
}

// What the lists of outfits, mounts, familiars and attached effects do in the same way.
namespace AppearanceList {
	/**
	 * Opens a file of the XML folder of the core.
	 * @param caller The name of the function, for the message of an error.
	 * @return false if the file cannot be read. The error is already in the log.
	 */
	bool readFile(pugi::xml_document &document, const std::string &fileName, const std::string &caller);

	/** A look type that the client does not have can crash it, so it is refused when the server checks unsafe scripts. */
	bool isUnsafeLookType(uint16_t lookType);

	template <typename Entry, typename Predicate>
	std::shared_ptr<Entry> findIf(const std::vector<std::shared_ptr<Entry>> &list, Predicate predicate) {
		const auto it = std::ranges::find_if(list, predicate);
		return it != list.end() ? *it : nullptr;
	}

	template <typename Entry>
	std::shared_ptr<Entry> findById(const std::vector<std::shared_ptr<Entry>> &list, uint16_t id) {
		return findIf(list, [id](const auto &entry) { return entry->id == id; });
	}

	/** Does not make a difference between upper and lower case. */
	template <typename Entry>
	std::shared_ptr<Entry> findByName(const std::vector<std::shared_ptr<Entry>> &list, const std::string &name) {
		return findIf(list, [&name](const auto &entry) { return strcasecmp(name.c_str(), entry->name.c_str()) == 0; });
	}
}
