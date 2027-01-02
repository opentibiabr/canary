/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/appearance/mounts/mounts.hpp"

#include "creatures/appearance/appearance_list.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

bool Mounts::reload() {
	m_mounts.clear();
	return loadFromXml();
}

bool Mounts::loadFromXml() {
	pugi::xml_document doc;
	if (!AppearanceList::readFile(doc, "mounts.xml", __FUNCTION__)) {
		return false;
	}

	load(doc.child("mounts"));
	return true;
}

void Mounts::load(const pugi::xml_node &list) {
	for (const auto &mountNode : list.children()) {
		const auto lookType = pugi::cast<uint16_t>(mountNode.attribute("clientid").value());
		if (AppearanceList::isUnsafeLookType(lookType)) {
			g_logger().warn("{} - An unregistered creature mount with id '{}' was blocked to prevent client crash.", "loadFromXml", lookType);
			continue;
		}

		m_mounts.emplace_back(std::make_shared<Mount>(
			static_cast<uint8_t>(pugi::cast<uint16_t>(mountNode.attribute("id").value())),
			lookType,
			mountNode.attribute("name").as_string(),
			pugi::cast<int32_t>(mountNode.attribute("speed").value()),
			mountNode.attribute("premium").as_bool(),
			mountNode.attribute("type").as_string()
		));
	}
}

std::shared_ptr<Mount> Mounts::getMountByID(uint8_t id) const {
	return AppearanceList::findById(m_mounts, id);
}

std::shared_ptr<Mount> Mounts::getMountByName(const std::string &name) const {
	return AppearanceList::findByName(m_mounts, name);
}

std::shared_ptr<Mount> Mounts::getMountByClientID(uint16_t clientId) const {
	return AppearanceList::findIf(m_mounts, [clientId](const auto &mount) { return mount->clientId == clientId; });
}
