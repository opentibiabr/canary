/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/appearance/attached_effects/attached_effects.hpp"

#include "creatures/appearance/appearance_list.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

namespace {
	template <typename Entry>
	void loadEntries(const pugi::xml_node &list, const char* nodeName, std::vector<std::shared_ptr<Entry>> &entries) {
		for (const auto &node : list.children(nodeName)) {
			entries.emplace_back(std::make_shared<Entry>(
				pugi::cast<uint16_t>(node.attribute("id").value()),
				node.attribute("name").as_string()
			));
		}
	}
}

bool AttachedEffects::reload() {
	m_auras.clear();
	m_shaders.clear();
	m_effects.clear();
	m_wings.clear();
	return loadFromXml();
}

bool AttachedEffects::loadFromXml() {
	pugi::xml_document doc;
	if (!AppearanceList::readFile(doc, "attachedeffects.xml", __FUNCTION__)) {
		return false;
	}

	load(doc.child("attachedeffects"));
	return true;
}

void AttachedEffects::load(const pugi::xml_node &list) {
	loadEntries(list, "aura", m_auras);
	loadEntries(list, "shader", m_shaders);
	loadEntries(list, "effect", m_effects);
	loadEntries(list, "wing", m_wings);
}

std::shared_ptr<Aura> AttachedEffects::getAuraByID(uint8_t id) const {
	return AppearanceList::findById(m_auras, id);
}

std::shared_ptr<Effect> AttachedEffects::getEffectByID(uint8_t id) const {
	return AppearanceList::findById(m_effects, id);
}

std::shared_ptr<Wing> AttachedEffects::getWingByID(uint8_t id) const {
	return AppearanceList::findById(m_wings, id);
}

std::shared_ptr<Shader> AttachedEffects::getShaderByID(uint8_t id) const {
	return AppearanceList::findById(m_shaders, id);
}

std::shared_ptr<Aura> AttachedEffects::getAuraByName(const std::string &name) const {
	return AppearanceList::findByName(m_auras, name);
}

std::shared_ptr<Effect> AttachedEffects::getEffectByName(const std::string &name) const {
	return AppearanceList::findByName(m_effects, name);
}

std::shared_ptr<Wing> AttachedEffects::getWingByName(const std::string &name) const {
	return AppearanceList::findByName(m_wings, name);
}

std::shared_ptr<Shader> AttachedEffects::getShaderByName(const std::string &name) const {
	return AppearanceList::findByName(m_shaders, name);
}
