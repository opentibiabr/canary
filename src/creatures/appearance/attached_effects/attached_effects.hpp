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

struct Aura {
	Aura(uint16_t initId, const std::string &name) :
		id(initId), name(name) { }
	uint16_t id;
	std::string name;
};

struct Shader {
	Shader(uint8_t initId, const std::string &name) :
		id(initId), name(name) { }
	uint8_t id;
	std::string name;
};

struct Effect {
	Effect(uint16_t initId, const std::string &name) :
		id(initId), name(name) { }
	uint16_t id;
	std::string name;
};

struct Wing {
	Wing(uint16_t initId, const std::string &name) :
		id(initId), name(name) { }
	uint16_t id;
	std::string name;
};

class AttachedEffects {
public:
	bool reload();
	bool loadFromXml();
	void load(const pugi::xml_node &list);

	std::shared_ptr<Aura> getAuraByID(uint8_t id) const;
	std::shared_ptr<Effect> getEffectByID(uint8_t id) const;
	std::shared_ptr<Wing> getWingByID(uint8_t id) const;
	std::shared_ptr<Shader> getShaderByID(uint8_t id) const;

	std::shared_ptr<Aura> getAuraByName(const std::string &name) const;
	std::shared_ptr<Shader> getShaderByName(const std::string &name) const;
	std::shared_ptr<Effect> getEffectByName(const std::string &name) const;
	std::shared_ptr<Wing> getWingByName(const std::string &name) const;

	[[nodiscard]] const std::vector<std::shared_ptr<Aura>> &getAuras() const {
		return m_auras;
	}
	[[nodiscard]] const std::vector<std::shared_ptr<Shader>> &getShaders() const {
		return m_shaders;
	}
	[[nodiscard]] const std::vector<std::shared_ptr<Effect>> &getEffects() const {
		return m_effects;
	}
	[[nodiscard]] const std::vector<std::shared_ptr<Wing>> &getWings() const {
		return m_wings;
	}

private:
	std::vector<std::shared_ptr<Aura>> m_auras;
	std::vector<std::shared_ptr<Shader>> m_shaders;
	std::vector<std::shared_ptr<Effect>> m_effects;
	std::vector<std::shared_ptr<Wing>> m_wings;
};
