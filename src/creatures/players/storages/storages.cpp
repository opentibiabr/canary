/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/storages/storages.hpp"

#include "config/configmanager.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <utility>
	#include <vector>

	#include <pugixml.hpp>
#endif

namespace {
	struct StorageRange {
		uint32_t start = 0;
		uint32_t end = 0;

		[[nodiscard]] bool overlaps(const StorageRange &other) const {
			return start <= other.end && other.start <= end;
		}
	};

	bool hasUppercase(const std::string &name) {
		return std::ranges::any_of(name, [](char letter) { return letter >= 'A' && letter <= 'Z'; });
	}
}

Storages &Storages::getInstance() {
	return inject<Storages>();
}

bool Storages::loadFromXML() {
	const auto file = g_configManager().getString(CORE_DIRECTORY) + "/XML/storages.xml";
	pugi::xml_document document;
	if (const auto result = document.load_file(file.c_str()); !result) {
		printXMLError(__FUNCTION__, file, result);
		return false;
	}

	load(document.child("storages"));
	return true;
}

void Storages::load(const pugi::xml_node &storagesNode) {
	std::map<std::string, uint32_t> names;
	std::vector<StorageRange> ranges;

	for (const auto &rangeNode : storagesNode.children("range")) {
		const StorageRange range { rangeNode.attribute("start").as_uint(), rangeNode.attribute("end").as_uint() };
		if (std::ranges::any_of(ranges, [&range](const auto &other) { return range.overlaps(other); })) {
			g_logger().warn("[Storages::load] - The range from {} to {} has keys of a range before it", range.start, range.end);
		}
		ranges.push_back(range);

		for (const auto &node : rangeNode.children("storage")) {
			const std::string name = node.attribute("name").as_string();
			if (hasUppercase(name)) {
				g_logger().warn("[Storages::load] - The storage '{}' has uppercase letters. Use lowercase words with dots between them", name);
			}

			// The file has the position inside the range. The sum of both may not fit in 32 bits.
			const auto key = uint64_t { range.start } + node.attribute("key").as_uint();
			if (key > range.end) {
				g_logger().error("[Storages::load] - The key {} of the storage '{}' is out of its range", key, name);
				continue;
			}

			if (!names.insert_or_assign(name, static_cast<uint32_t>(key)).second) {
				g_logger().warn("[Storages::load] - The storage '{}' is there more than once. The last one is used", name);
			}
		}
	}

	m_storageMap = std::move(names);
}

const std::map<std::string, uint32_t> &Storages::getStorageMap() const {
	return m_storageMap;
}
