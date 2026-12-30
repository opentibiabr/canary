/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/players/vocations/level_costs.hpp"
#include "creatures/players/vocations/vocation_data.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <string>
	#include <vector>

	#include <absl/numeric/int128.h>
#endif

enum class WheelGemQuality_t : uint8_t;
enum class WheelGemSupremeModifier_t : uint8_t;

// One vocation. It never changes, so a player can keep it while the registry loads the file again.
//
// The combat asks for the costs, the ids and the factors in every hit, so they are ready since the construction.
class Vocation {
public:
	// With the default of every value and without supreme modifiers.
	explicit Vocation(uint16_t id);
	Vocation(uint16_t id, VocationData data, std::vector<WheelGemSupremeModifier_t> supremeGemModifiers);

	[[nodiscard]] uint16_t getId() const noexcept {
		return m_id;
	}
	[[nodiscard]] uint8_t getClientId() const noexcept {
		return m_data.clientId;
	}
	[[nodiscard]] uint8_t getBaseId() const noexcept {
		return m_data.baseId;
	}
	[[nodiscard]] uint32_t getFromVocation() const noexcept {
		return m_data.fromVocation;
	}
	[[nodiscard]] const std::string &getVocName() const noexcept {
		return m_data.name;
	}
	[[nodiscard]] const std::string &getVocDescription() const noexcept {
		return m_data.description;
	}
	[[nodiscard]] uint16_t getAvatarLookType() const noexcept {
		return m_data.avatarLookType;
	}
	[[nodiscard]] bool getMagicShield() const noexcept {
		return m_data.hasMagicShield;
	}
	[[nodiscard]] bool canCombat() const noexcept {
		return m_data.canCombat;
	}
	[[nodiscard]] const VocationFactors &getFactors() const noexcept {
		return m_data.factors;
	}

	// The tries to go from the level before to this one. 0 for the first level, and when the level cannot be reached.
	[[nodiscard]] uint64_t getReqSkillTries(uint8_t skill, uint16_t level) const noexcept {
		return hasSkillStep(skill, level) ? m_skillCosts[skill].getCost(static_cast<uint32_t>(level - firstTrainedLevel)) : 0;
	}
	// The tries to go from the first level to this one.
	[[nodiscard]] absl::uint128 getTotalSkillTries(uint8_t skill, uint16_t level) const noexcept {
		return hasSkillStep(skill, level) ? m_skillCosts[skill].getTotal(static_cast<uint32_t>(level - firstTrainedLevel)) : absl::uint128(0);
	}
	// The same two questions about the mana to spend for a magic level.
	[[nodiscard]] uint64_t getReqMana(uint32_t magLevel) const noexcept {
		return magLevel > 0 ? m_manaCosts.getCost(magLevel - 1) : 0;
	}
	[[nodiscard]] absl::uint128 getTotalMana(uint32_t magLevel) const noexcept {
		return magLevel > 0 ? m_manaCosts.getTotal(magLevel - 1) : absl::uint128(0);
	}

	// What a player gains with each level. The capacity is in hundredths.
	[[nodiscard]] uint32_t getHPGain() const noexcept {
		return m_data.healthGain;
	}
	[[nodiscard]] uint32_t getManaGain() const noexcept {
		return m_data.manaGain;
	}
	[[nodiscard]] uint32_t getCapGain() const noexcept {
		return m_data.capacityGain * 100;
	}

	[[nodiscard]] uint8_t getSoulMax() const noexcept {
		return m_data.soulMax;
	}
	[[nodiscard]] uint32_t getBaseAttackSpeed() const noexcept {
		return m_data.attackSpeed;
	}
	[[nodiscard]] uint32_t getBaseSpeed() const noexcept {
		return m_data.baseSpeed;
	}

	// These include the rates of config.lua, which are read at each call.
	[[nodiscard]] uint32_t getHealthGainTicks() const;
	[[nodiscard]] uint32_t getHealthGainAmount() const;
	[[nodiscard]] uint32_t getManaGainTicks() const;
	[[nodiscard]] uint32_t getManaGainAmount() const;
	[[nodiscard]] uint32_t getSoulGainTicks() const;
	[[nodiscard]] uint32_t getAttackSpeed() const;

	// The supreme modifiers that a gem of this vocation can have, in the order of the enum.
	[[nodiscard]] const std::vector<WheelGemSupremeModifier_t> &getSupremeGemModifiers() const noexcept {
		return m_supremeGemModifiers;
	}
	// The id of the item, or 0 when the vocation has no gem of this quality or the item does not exist.
	[[nodiscard]] uint16_t getWheelGemId(WheelGemQuality_t quality) const;

private:
	// Every skill begins at level 10, so this is the first level that costs something.
	static constexpr uint16_t firstTrainedLevel = 11;

	[[nodiscard]] bool hasSkillStep(uint8_t skill, uint16_t level) const noexcept {
		return skill < m_skillCosts.size() && level >= firstTrainedLevel;
	}

	uint16_t m_id = 0;
	VocationData m_data;
	std::array<LevelCosts, vocationSkillCount> m_skillCosts;
	LevelCosts m_manaCosts;
	std::vector<WheelGemSupremeModifier_t> m_supremeGemModifiers;
};

// All the vocations of the server. A load makes new ones, and who holds a vocation of before keeps it.
class Vocations {
public:
	Vocations() = default;

	Vocations(const Vocations &) = delete;
	Vocations &operator=(const Vocations &) = delete;

	[[nodiscard]] static Vocations &getInstance();

	// Reads XML/vocations.xml of the core directory and replaces all the vocations. False when the file cannot be read, and then
	// nothing changes.
	[[nodiscard]] bool loadFromXml();
	[[nodiscard]] bool reload();
	// Replaces all the vocations with new ones that have these values, by id.
	void replaceAll(const std::map<uint16_t, VocationData> &loadedData);

	// Null, with a warning, when the id does not exist.
	[[nodiscard]] std::shared_ptr<Vocation> getVocation(uint16_t id) const;
	[[nodiscard]] const std::map<uint16_t, std::shared_ptr<Vocation>> &getVocations() const noexcept {
		return m_vocations;
	}
	// The first id with this name, in upper or lower case. VOCATION_NONE, which is also a vocation, when there is none.
	[[nodiscard]] uint16_t getVocationId(const std::string &name) const;
	// The first id, other than this one, that is a promotion of it. VOCATION_NONE when there is none.
	[[nodiscard]] uint16_t getPromotedVocation(uint16_t vocationId) const;

private:
	std::map<uint16_t, std::shared_ptr<Vocation>> m_vocations;
};

constexpr auto g_vocations = Vocations::getInstance;
