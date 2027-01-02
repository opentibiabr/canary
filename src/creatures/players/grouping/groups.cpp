/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/grouping/groups.hpp"

#include "config/configmanager.hpp"
#include "lib/logging/logger.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <utility>

	#include <pugixml.hpp>
#endif

namespace {
	void readFlags(Group &group, const pugi::xml_node &groupNode) {
		// The number has the first eight flags, one in each bit.
		const auto firstFlags = static_cast<uint8_t>(groupNode.attribute("flags").as_uint());
		for (uint8_t bit = 0; bit < 8; ++bit) {
			group.flags[bit] = (firstFlags >> bit & 1) != 0;
		}

		// Each other flag is a node with one attribute, which has the name of the flag.
		for (const auto &flagNode : groupNode.child("flags").children()) {
			const auto attribute = flagNode.first_attribute();
			if (!attribute.as_bool()) {
				continue;
			}

			const auto flag = magic_enum::enum_cast<PlayerFlags_t>(attribute.name(), magic_enum::case_insensitive);
			if (!flag || *flag == PlayerFlags_t::FlagLast) {
				g_logger().warn("[Groups::load] - The flag '{}' of the group '{}' does not exist", attribute.name(), group.name);
				continue;
			}
			group.flags[Groups::getFlagNumber(*flag)] = true;
		}
	}

	std::shared_ptr<Group> readGroup(const pugi::xml_node &node) {
		auto group = std::make_shared<Group>();
		group->id = pugi::cast<uint32_t>(node.attribute("id").value());
		group->name = node.attribute("name").as_string();
		group->access = node.attribute("access").as_bool();
		group->maxDepotItems = pugi::cast<uint32_t>(node.attribute("maxdepotitems").value());
		group->maxVipEntries = pugi::cast<uint32_t>(node.attribute("maxvipentries").value());
		readFlags(*group, node);
		return group;
	}
}

uint8_t Groups::getFlagNumber(PlayerFlags_t playerFlags) {
	return magic_enum::enum_integer(playerFlags);
}

PlayerFlags_t Groups::getFlagFromNumber(uint8_t value) {
	return magic_enum::enum_value<PlayerFlags_t>(value);
}

bool Groups::load() {
	const auto file = g_configManager().getString(CORE_DIRECTORY) + "/XML/groups.xml";
	pugi::xml_document document;
	if (const auto result = document.load_file(file.c_str()); !result) {
		printXMLError(__FUNCTION__, file, result);
		return false;
	}

	load(document.child("groups"));
	return true;
}

bool Groups::reload() {
	return load();
}

void Groups::load(const pugi::xml_node &groupsNode) {
	std::vector<std::shared_ptr<Group>> groups;
	for (const auto &node : groupsNode.children()) {
		groups.push_back(readGroup(node));
	}
	m_groups = std::move(groups);
}

std::shared_ptr<Group> Groups::getGroup(uint16_t id) const {
	const auto it = std::ranges::find_if(m_groups, [id](const auto &group) { return group->id == id; });
	return it != m_groups.end() ? *it : nullptr;
}

std::vector<std::shared_ptr<Group>> &Groups::getGroups() {
	return m_groups;
}
