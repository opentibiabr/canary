/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/grouping/familiars.hpp"

#include "creatures/appearance/appearance_list.hpp"
#include "lib/di/container.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

Familiars &Familiars::getInstance() {
	return inject<Familiars>();
}

bool Familiars::reload() {
	for (auto &familiarsVector : m_familiars) {
		familiarsVector.clear();
	}
	return loadFromXml();
}

const std::vector<std::shared_ptr<Familiar>> &Familiars::getFamiliars(uint16_t vocation) const {
	// A vocation of the data can have an id that the list does not have.
	static const std::vector<std::shared_ptr<Familiar>> none;
	return vocation < m_familiars.size() ? m_familiars[vocation] : none;
}

bool Familiars::loadFromXml() {
	pugi::xml_document doc;
	if (!AppearanceList::readFile(doc, "familiars.xml", __FUNCTION__)) {
		return false;
	}

	load(doc.child("familiars"));
	return true;
}

void Familiars::load(const pugi::xml_node &list) {
	for (const auto &familiarsNode : list.children()) {
		pugi::xml_attribute attr;
		if ((attr = familiarsNode.attribute("enabled")) && !attr.as_bool()) {
			continue;
		}

		if (!((attr = familiarsNode.attribute("vocation")))) {
			g_logger().warn("[Familiars::loadFromXml] - Missing familiar vocation.");
			continue;
		}

		auto vocation = pugi::cast<uint16_t>(attr.value());
		if (vocation > VOCATION_LAST) {
			g_logger().warn("[Familiars::loadFromXml] - Invalid familiar vocation {}", vocation);
			continue;
		}

		pugi::xml_attribute lookTypeAttribute = familiarsNode.attribute("lookType");
		if (!lookTypeAttribute) {
			g_logger().warn("[Familiars::loadFromXml] - Missing looktype on familiar.");
			continue;
		}

		m_familiars[vocation].emplace_back(std::make_shared<Familiar>(
			familiarsNode.attribute("name").as_string(),
			pugi::cast<uint16_t>(lookTypeAttribute.value()),
			familiarsNode.attribute("premium").as_bool(),
			familiarsNode.attribute("unlocked").as_bool(true),
			familiarsNode.attribute("type").as_string()
		));
	}
}

std::shared_ptr<Familiar> Familiars::getFamiliarByLookType(uint16_t vocation, uint16_t lookType) const {
	return AppearanceList::findIf(getFamiliars(vocation), [lookType](const auto &familiar) { return familiar->lookType == lookType; });
}
