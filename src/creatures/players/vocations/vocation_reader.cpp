/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/vocation_reader.hpp"

#include "creatures/players/vocations/vocation_data.hpp"
#include "lib/logging/log_with_spd_log.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <map>
	#include <string>
	#include <string_view>
	#include <variant>

	#include <pugixml.hpp>
#endif

namespace {
	using VocationField = std::variant<
		std::string VocationData::*,
		bool VocationData::*,
		uint8_t VocationData::*,
		uint16_t VocationData::*,
		uint32_t VocationData::*,
		float VocationData::*>;

	struct VocationAttribute {
		const char* name;
		VocationField field;
	};

	constexpr std::array vocationAttributes {
		VocationAttribute { "name", &VocationData::name },
		VocationAttribute { "description", &VocationData::description },
		VocationAttribute { "clientid", &VocationData::clientId },
		VocationAttribute { "baseid", &VocationData::baseId },
		VocationAttribute { "fromvoc", &VocationData::fromVocation },
		VocationAttribute { "avatarlooktype", &VocationData::avatarLookType },
		VocationAttribute { "magicshield", &VocationData::hasMagicShield },
		VocationAttribute { "canCombat", &VocationData::canCombat },
		VocationAttribute { "gaincap", &VocationData::capacityGain },
		VocationAttribute { "gainhp", &VocationData::healthGain },
		VocationAttribute { "gainmana", &VocationData::manaGain },
		VocationAttribute { "soulmax", &VocationData::soulMax },
		VocationAttribute { "attackspeed", &VocationData::attackSpeed },
		VocationAttribute { "basespeed", &VocationData::baseSpeed },
		VocationAttribute { "manamultiplier", &VocationData::manaMultiplier },
	};

	struct RegenerationAttribute {
		const char* name;
		uint32_t VocationRegeneration::*field;
	};

	constexpr std::array regenerationAttributes {
		RegenerationAttribute { "gainhpticks", &VocationRegeneration::healthTicks },
		RegenerationAttribute { "gainhpamount", &VocationRegeneration::healthAmount },
		RegenerationAttribute { "gainmanaticks", &VocationRegeneration::manaTicks },
		RegenerationAttribute { "gainmanaamount", &VocationRegeneration::manaAmount },
		RegenerationAttribute { "gainsoulticks", &VocationRegeneration::soulTicks },
	};

	struct FactorAttribute {
		std::string_view element;
		const char* name;
		float VocationFactors::*factor;
	};

	constexpr std::array factorAttributes {
		FactorAttribute { "formula", "meleeDamage", &VocationFactors::meleeDamage },
		FactorAttribute { "formula", "distDamage", &VocationFactors::distanceDamage },
		FactorAttribute { "formula", "defense", &VocationFactors::defense },
		FactorAttribute { "formula", "armor", &VocationFactors::armor },
		FactorAttribute { "mitigation", "multiplier", &VocationFactors::mitigation },
		FactorAttribute { "mitigation", "primaryShield", &VocationFactors::primaryShield },
		FactorAttribute { "mitigation", "secondaryShield", &VocationFactors::secondaryShield },
		FactorAttribute { "pvp", "damageReceivedMultiplier", &VocationFactors::pvpDamageReceived },
		FactorAttribute { "pvp", "damageDealtMultiplier", &VocationFactors::pvpDamageDealt },
	};

	template <typename T>
	void readValue(const pugi::xml_attribute &attribute, T &value) {
		value = pugi::cast<T>(attribute.value());
	}

	void readValue(const pugi::xml_attribute &attribute, std::string &value) {
		value = attribute.value();
	}

	void readValue(const pugi::xml_attribute &attribute, bool &value) {
		value = attribute.as_bool();
	}

	// A number above 255 is not an error, it wraps.
	void readValue(const pugi::xml_attribute &attribute, uint8_t &value) {
		value = static_cast<uint8_t>(pugi::cast<uint16_t>(attribute.value()));
	}

	void readAttributes(const pugi::xml_node &node, VocationData &vocation) {
		for (const auto &[name, field] : vocationAttributes) {
			const auto attribute = node.attribute(name);
			if (!attribute) {
				continue;
			}
			std::visit([&attribute, &vocation](const auto member) { readValue(attribute, vocation.*member); }, field);
		}
	}

	void readRegeneration(const pugi::xml_node &node, VocationRegeneration &regeneration) {
		for (const auto &[name, field] : regenerationAttributes) {
			if (const auto attribute = node.attribute(name)) {
				readValue(attribute, regeneration.*field);
			}
		}
	}

	void readFactors(const pugi::xml_node &node, VocationFactors &factors) {
		for (const auto &[element, name, factor] : factorAttributes) {
			if (!caseInsensitiveCompare(element, node.name())) {
				continue;
			}
			if (const auto attribute = node.attribute(name)) {
				readValue(attribute, factors.*factor);
			}
		}
	}

	void readSkill(const pugi::xml_node &node, uint16_t vocationId, VocationData &vocation) {
		const auto id = node.attribute("id");
		if (!id) {
			g_logger().warn("[Vocations] Missing skill id for vocation: {}", vocationId);
			return;
		}

		const auto skill = pugi::cast<uint16_t>(id.value());
		if (skill >= vocation.skillMultipliers.size()) {
			g_logger().warn("[Vocations] No valid skill id: {} for vocation: {}", skill, vocationId);
			return;
		}
		// Without the attribute it becomes 0, not the default of the skill.
		readValue(node.attribute("multiplier"), vocation.skillMultipliers[skill]);
	}

	void readGem(const pugi::xml_node &node, VocationData &vocation) {
		const auto quality = pugi::cast<uint8_t>(node.attribute("quality").value());
		if (quality < vocation.gemNames.size()) {
			vocation.gemNames[quality] = node.attribute("name").value();
		}
	}

	void readChild(const pugi::xml_node &node, uint16_t vocationId, VocationData &vocation) {
		const std::string_view element = node.name();
		if (caseInsensitiveCompare(element, "skill")) {
			readSkill(node, vocationId, vocation);
		} else if (caseInsensitiveCompare(element, "gem")) {
			readGem(node, vocation);
		} else {
			readFactors(node, vocation.factors);
		}
	}
}

std::map<uint16_t, VocationData> readVocations(const pugi::xml_document &document) {
	std::map<uint16_t, VocationData> vocations;
	for (const auto &node : document.child("vocations").children()) {
		const auto idAttribute = node.attribute("id");
		if (!idAttribute) {
			g_logger().warn("[Vocations] Missing vocation id");
			continue;
		}

		const auto id = pugi::cast<uint16_t>(idAttribute.value());
		// A repeated id continues with the values of the element before it.
		auto &vocation = vocations[id];
		readAttributes(node, vocation);
		readRegeneration(node, vocation.regeneration);
		for (const auto &child : node.children()) {
			readChild(child, id, vocation);
		}
	}
	return vocations;
}
