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
	#include <memory>
	#include <string>
	#include <vector>
#endif

namespace pugi {
	class xml_node;
}

struct Mount {
	Mount(uint8_t initId, uint16_t initClientId, std::string initName, int32_t initSpeed, bool initPremium, std::string initType) :
		name(std::move(initName)), speed(initSpeed), clientId(initClientId), id(initId), premium(initPremium),
		type(std::move(initType)) { }

	std::string name;
	int32_t speed;
	uint16_t clientId;
	uint8_t id;
	bool premium;
	std::string type;
};

class Mounts {
public:
	bool reload();
	bool loadFromXml();
	void load(const pugi::xml_node &list);
	std::shared_ptr<Mount> getMountByID(uint8_t id) const;
	std::shared_ptr<Mount> getMountByName(const std::string &name) const;
	std::shared_ptr<Mount> getMountByClientID(uint16_t clientId) const;

	[[nodiscard]] const std::vector<std::shared_ptr<Mount>> &getMounts() const {
		return m_mounts;
	}

private:
	// In the order of the file.
	std::vector<std::shared_ptr<Mount>> m_mounts;
};
