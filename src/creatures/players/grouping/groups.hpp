/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <memory>
	#include <string>
	#include <vector>

	#include <magic_enum/magic_enum.hpp>
#endif

namespace pugi {
	class xml_node;
}

struct Group {
	std::string name;
	std::array<bool, magic_enum::enum_integer(PlayerFlags_t::FlagLast)> flags { false };
	uint32_t maxDepotItems = 0;
	uint32_t maxVipEntries = 0;
	uint16_t id = 0;
	bool access = false;
};

/** The groups of data/XML/groups.xml. Who is online keeps the group of the login, also after a reload. */
class Groups {
public:
	static uint8_t getFlagNumber(PlayerFlags_t playerFlags);
	static PlayerFlags_t getFlagFromNumber(uint8_t value);

	/** Reads the file. If it cannot be read, the groups stay as they were. */
	bool load();
	bool reload();
	/** Replaces the groups with the ones of this node. */
	void load(const pugi::xml_node &groupsNode);

	[[nodiscard]] std::shared_ptr<Group> getGroup(uint16_t id) const;
	std::vector<std::shared_ptr<Group>> &getGroups();

private:
	std::vector<std::shared_ptr<Group>> m_groups;
};
