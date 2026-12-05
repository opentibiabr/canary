#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>

#include "wizard/progression/wizard_progression_config.hpp"
#include "wizard/progression/wizard_knowledge_types.hpp"

enum class WizardSkill : uint8_t {
	MAGICAL_POWER,
	MAGICAL_CONTROL,
	MAGICAL_KNOWLEDGE,
	SKILL_COMBAT
};

enum class WizardAffinity : uint8_t {
	NONE,
	ARCHMAGE,
	OVERLORD,
	ALCHEMIST,
	DUELIST
};

inline const char* wizardAffinityToString(const WizardAffinity affinity) {
	switch (affinity) {
		case WizardAffinity::ARCHMAGE:
			return "ARCHMAGE";
		case WizardAffinity::OVERLORD:
			return "OVERLORD";
		case WizardAffinity::ALCHEMIST:
			return "ALCHEMIST";
		case WizardAffinity::DUELIST:
			return "DUELIST";
		case WizardAffinity::NONE:
		default:
			return "NONE";
	}
}

inline bool parseWizardAffinity(std::string_view value, WizardAffinity &out) {
	std::string upper;
	upper.reserve(value.size());
	for (const unsigned char ch : value) {
		if (!std::isspace(ch)) {
			upper.push_back(static_cast<char>(std::toupper(ch)));
		}
	}
	if (upper == "NONE") {
		out = WizardAffinity::NONE;
		return true;
	}
	if (upper == "ARCHMAGE") {
		out = WizardAffinity::ARCHMAGE;
		return true;
	}
	if (upper == "OVERLORD") {
		out = WizardAffinity::OVERLORD;
		return true;
	}
	if (upper == "ALCHEMIST") {
		out = WizardAffinity::ALCHEMIST;
		return true;
	}
	if (upper == "DUELIST") {
		out = WizardAffinity::DUELIST;
		return true;
	}
	return false;
}

struct WizardSkillSnapshot {
	uint16_t magicalPower = 1;
	uint16_t magicalControl = 1;
	uint16_t magicalKnowledge = 1;
	uint16_t skillCombat = 1;

	uint64_t magicalPowerXp = 0;
	uint64_t magicalControlXp = 0;
	uint64_t magicalKnowledgeXp = 0;
	uint64_t skillCombatXp = 0;
	WizardAffinity affinity = WizardAffinity::NONE;

	[[nodiscard]] static uint16_t normalize(const int32_t value) {
		const auto &limits = g_wizardProgression().get().skills;
		return static_cast<uint16_t>(std::clamp<int32_t>(value, limits.min, limits.max));
	}

	[[nodiscard]] uint16_t getMagicalPower() const {
		return normalize(magicalPower);
	}

	[[nodiscard]] uint16_t getMagicalControl() const {
		return normalize(magicalControl);
	}

	[[nodiscard]] uint16_t getMagicalKnowledge() const {
		return normalize(magicalKnowledge);
	}

	[[nodiscard]] uint16_t getSkillCombat() const {
		return normalize(skillCombat);
	}

	[[nodiscard]] uint16_t get(WizardSkill skill) const {
		switch (skill) {
			case WizardSkill::MAGICAL_POWER:
				return getMagicalPower();
			case WizardSkill::MAGICAL_CONTROL:
				return getMagicalControl();
			case WizardSkill::MAGICAL_KNOWLEDGE:
				return getMagicalKnowledge();
			case WizardSkill::SKILL_COMBAT:
				return getSkillCombat();
		}
		return 1;
	}

	void set(WizardSkill skill, int32_t value) {
		const auto normalized = normalize(value);
		switch (skill) {
			case WizardSkill::MAGICAL_POWER:
				magicalPower = normalized;
				break;
			case WizardSkill::MAGICAL_CONTROL:
				magicalControl = normalized;
				break;
			case WizardSkill::MAGICAL_KNOWLEDGE:
				magicalKnowledge = normalized;
				break;
			case WizardSkill::SKILL_COMBAT:
				skillCombat = normalized;
				break;
		}
	}

	[[nodiscard]] uint64_t getXp(WizardSkill skill) const {
		switch (skill) {
			case WizardSkill::MAGICAL_POWER:
				return magicalPowerXp;
			case WizardSkill::MAGICAL_CONTROL:
				return magicalControlXp;
			case WizardSkill::MAGICAL_KNOWLEDGE:
				return magicalKnowledgeXp;
			case WizardSkill::SKILL_COMBAT:
				return skillCombatXp;
		}
		return 0;
	}

	void setXp(WizardSkill skill, uint64_t xp) {
		switch (skill) {
			case WizardSkill::MAGICAL_POWER:
				magicalPowerXp = xp;
				break;
			case WizardSkill::MAGICAL_CONTROL:
				magicalControlXp = xp;
				break;
			case WizardSkill::MAGICAL_KNOWLEDGE:
				magicalKnowledgeXp = xp;
				break;
			case WizardSkill::SKILL_COMBAT:
				skillCombatXp = xp;
				break;
		}
	}

	[[nodiscard]] WizardAffinity getAffinity() const {
		return affinity;
	}

	void setAffinity(WizardAffinity newAffinity) {
		affinity = newAffinity;
	}
};

struct WizardSpellProgress {
	uint16_t knowledge = 0;
	uint16_t mastery = 0;
	bool learned = false;
	uint64_t uses = 0;
	uint64_t masteryXp = 0;
	WizardKnowledgeSourceMask knowledgeSources = 0;
};
