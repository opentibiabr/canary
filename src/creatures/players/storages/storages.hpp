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
	#include <cstdint>
	#include <map>
	#include <string>
#endif

namespace pugi {
	class xml_node;
}

/// The names that `XML/storages.xml` gives to storage keys.
class Storages {
public:
	Storages() = default;

	// Singleton - ensures we don't accidentally copy it
	Storages(const Storages &) = delete;
	void operator=(const Storages &) = delete;

	static Storages &getInstance();

	bool loadFromXML();

	/// Replaces the names with the ones of the node. What looks wrong in it goes to the log.
	void load(const pugi::xml_node &storagesNode);

	const std::map<std::string, uint32_t> &getStorageMap() const;

private:
	std::map<std::string, uint32_t> m_storageMap;
};

constexpr auto g_storages = Storages::getInstance;
