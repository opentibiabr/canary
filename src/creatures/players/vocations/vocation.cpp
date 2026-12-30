/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/vocation.hpp"

#include "config/configmanager.hpp"
#include "creatures/players/vocations/vocation_reader.hpp"
#include "enums/player_wheel.hpp"
#include "items/item.hpp"
#include "lib/di/container.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <optional>
	#include <string_view>
	#include <utility>

	#include <magic_enum/magic_enum.hpp>
	#include <pugixml.hpp>
#endif

static_assert(static_cast<size_t>(WheelGemQuality_t::Greater) + 1 == vocationGemCount);

namespace {
	// The cost of the first level that is trained. The critical hit and the leeches, which are the last skills, cannot be trained.
	constexpr std::array<uint32_t, vocationSkillCount> firstSkillTries { 50, 50, 50, 50, 30, 100, 20 };
	constexpr uint32_t firstLevelMana = 1600;

	[[nodiscard]] std::array<LevelCosts, vocationSkillCount> calculateSkillCosts(const std::array<float, vocationSkillCount> &multipliers) {
		std::array<LevelCosts, vocationSkillCount> costs;
		for (size_t skill = 0; skill < costs.size(); ++skill) {
			costs[skill] = LevelCosts(firstSkillTries[skill], multipliers[skill]);
		}
		return costs;
	}

	// A rate can be 0 or negative, and a result that is not possible becomes 0.
	[[nodiscard]] uint32_t withoutDecimals(float value) {
		constexpr float firstTooLarge = 4294967296.0f; // 2^32
		const bool isValid = value >= 0.0f && value < firstTooLarge;
		return isValid ? static_cast<uint32_t>(value) : 0;
	}

	[[nodiscard]] uint32_t divideByRate(uint32_t value, ConfigKey_t rate) {
		return withoutDecimals(static_cast<float>(value) / g_configManager().getFloat(rate));
	}

	[[nodiscard]] uint32_t multiplyByRate(uint32_t value, ConfigKey_t rate) {
		return withoutDecimals(static_cast<float>(value) * g_configManager().getFloat(rate));
	}

	// The name of a supreme modifier begins with the vocations that can have it, such as "SorcererDruid_UltimateHealing". The ones
	// that begin with "General" are for everyone, also for a vocation without a base.
	[[nodiscard]] std::vector<WheelGemSupremeModifier_t> findSupremeModifiers(const std::optional<std::string> &baseName) {
		std::vector<WheelGemSupremeModifier_t> modifiers;
		for (const auto &[modifier, modifierName] : magic_enum::enum_entries<WheelGemSupremeModifier_t>()) {
			const auto owners = asLowerCaseString(std::string(modifierName.substr(0, modifierName.find('_'))));
			const bool isOfBase = baseName && owners.find(*baseName) != std::string::npos;
			if (isOfBase || owners == "general") {
				modifiers.push_back(modifier);
			}
		}
		return modifiers;
	}

	// In lower case. Nothing, with a warning, when the base does not exist.
	[[nodiscard]] std::optional<std::string> findBaseName(const std::map<uint16_t, VocationData> &loadedData, uint16_t id, uint8_t baseId) {
		const auto base = loadedData.find(baseId);
		if (base == loadedData.end()) {
			g_logger().warn("[Vocations] Vocation {} has a base vocation that does not exist: {}", id, baseId);
			return std::nullopt;
		}
		return asLowerCaseString(base->second.name);
	}
}

Vocation::Vocation(uint16_t id) :
	Vocation(id, {}, {}) { }

Vocation::Vocation(uint16_t id, VocationData data, std::vector<WheelGemSupremeModifier_t> supremeGemModifiers) :
	m_id(id),
	m_data(std::move(data)),
	m_skillCosts(calculateSkillCosts(m_data.skillMultipliers)),
	m_manaCosts(firstLevelMana, m_data.manaMultiplier),
	m_supremeGemModifiers(std::move(supremeGemModifiers)) { }

uint32_t Vocation::getHealthGainTicks() const {
	return divideByRate(m_data.regeneration.healthTicks, RATE_HEALTH_REGEN_SPEED);
}

uint32_t Vocation::getHealthGainAmount() const {
	return multiplyByRate(m_data.regeneration.healthAmount, RATE_HEALTH_REGEN);
}

uint32_t Vocation::getManaGainTicks() const {
	return divideByRate(m_data.regeneration.manaTicks, RATE_MANA_REGEN_SPEED);
}

uint32_t Vocation::getManaGainAmount() const {
	return multiplyByRate(m_data.regeneration.manaAmount, RATE_MANA_REGEN);
}

uint32_t Vocation::getSoulGainTicks() const {
	return divideByRate(m_data.regeneration.soulTicks, RATE_SOUL_REGEN_SPEED);
}

uint32_t Vocation::getAttackSpeed() const {
	return divideByRate(m_data.attackSpeed, RATE_ATTACK_SPEED);
}

uint16_t Vocation::getWheelGemId(WheelGemQuality_t quality) const {
	const auto index = static_cast<size_t>(quality);
	if (index >= m_data.gemNames.size() || m_data.gemNames[index].empty()) {
		return 0;
	}
	// The items are loaded after the vocations, and they can be loaded again.
	return Item::items.getItemIdByName(m_data.gemNames[index]);
}

Vocations &Vocations::getInstance() {
	return inject<Vocations>();
}

bool Vocations::loadFromXml() {
	const auto file = g_configManager().getString(CORE_DIRECTORY) + "/XML/vocations.xml";
	pugi::xml_document document;
	if (const auto result = document.load_file(file.c_str()); !result) {
		printXMLError("Vocations", file, result);
		return false;
	}

	replaceAll(readVocations(document));
	return true;
}

bool Vocations::reload() {
	return loadFromXml();
}

void Vocations::replaceAll(const std::map<uint16_t, VocationData> &loadedData) {
	std::map<uint16_t, std::shared_ptr<Vocation>> vocations;
	for (const auto &[id, data] : loadedData) {
		vocations.try_emplace(id, std::make_shared<Vocation>(id, data, findSupremeModifiers(findBaseName(loadedData, id, data.baseId))));
	}
	m_vocations = std::move(vocations);
}

std::shared_ptr<Vocation> Vocations::getVocation(uint16_t id) const {
	const auto found = m_vocations.find(id);
	if (found == m_vocations.end()) {
		g_logger().warn("[Vocations] Vocation {} not found", id);
		return nullptr;
	}
	return found->second;
}

uint16_t Vocations::getVocationId(const std::string &name) const {
	const auto found = std::ranges::find_if(m_vocations, [&name](const auto &entry) {
		return caseInsensitiveCompare(entry.second->getVocName(), name);
	});
	return found != m_vocations.end() ? found->first : static_cast<uint16_t>(VOCATION_NONE);
}

uint16_t Vocations::getPromotedVocation(uint16_t vocationId) const {
	const auto found = std::ranges::find_if(m_vocations, [vocationId](const auto &entry) {
		return entry.first != vocationId && entry.second->getFromVocation() == vocationId;
	});
	return found != m_vocations.end() ? found->first : static_cast<uint16_t>(VOCATION_NONE);
}
