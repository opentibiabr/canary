#pragma once

#include "wizard/progression/wizard_knowledge_types.hpp"
#include "wizard/progression/wizard_progression_config.hpp"
#include "wizard/skills/wizard_skill.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstddef>
	#include <cstdint>
	#include <memory>
#endif

class Player;

struct WizardSkillGainResult {
	WizardSkill skill = WizardSkill::MAGICAL_POWER;
	uint16_t oldLevel = 1;
	uint16_t newLevel = 1;
	uint64_t xpGranted = 0;
	uint64_t totalXp = 0;
};

class WizardSkillProgressionSystem {
public:
	[[nodiscard]] static uint64_t calculateThreshold(uint16_t level);
	[[nodiscard]] static uint16_t calculateLevel(uint64_t xp);
	[[nodiscard]] static const WizardAffinityBonusConfig &getAffinityBonus(WizardAffinity affinity);
	[[nodiscard]] static double getSkillXpMultiplier(WizardAffinity affinity, WizardSkill skill);

	static WizardSkillGainResult addSkillXp(const std::shared_ptr<Player> &player, WizardSkill skill, uint64_t baseXp);
	static bool setSkillLevel(const std::shared_ptr<Player> &player, WizardSkill skill, int32_t level);
	static bool setAffinity(const std::shared_ptr<Player> &player, WizardAffinity affinity);

	static void grantCombatExperience(const std::shared_ptr<Player> &player, std::size_t affectedTargets, std::size_t affectedPlayers);
	static void grantBrewingExperience(const std::shared_ptr<Player> &player);
	static WizardSkillGainResult grantDiscoveryExperience(const std::shared_ptr<Player> &player, WizardKnowledgeSource source, uint64_t explicitXp = 0);
	static WizardSkillGainResult grantLearningExperience(const std::shared_ptr<Player> &player, bool isRecipe);
};
