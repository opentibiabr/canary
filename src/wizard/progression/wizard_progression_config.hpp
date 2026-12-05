#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct WizardSkillLimits {
	uint16_t min = 1;
	uint16_t max = 100;
};

struct WizardManaConfig {
	uint32_t base = 100;
	uint32_t powerMultiplier = 8;
	uint32_t controlMultiplier = 2;
	double controlMaxReduction = 0.15;
	double masteryMaxReduction = 0.10;
	double maxTotalReduction = 0.25;
};

struct WizardRecoveryConfig {
	uint32_t defaultMs = 2000;
	uint32_t minimumMs = 1500;
	double controlMaxReduction = 0.12;
	double masteryMaxReduction = 0.08;
	double maxTotalReduction = 0.20;
};

struct WizardCastConfig {
	double combatSkillMaxReduction = 0.10;
	double masteryMaxReduction = 0.05;
};

struct WizardValueLimits {
	uint16_t min = 0;
	uint16_t max = 100;
};

struct WizardXpBand {
	uint16_t throughLevel = 0;
	uint64_t xpPerLevel = 0;
};

struct WizardMasteryCurveConfig {
	WizardValueLimits limits;
	std::vector<WizardXpBand> bands;
};

struct WizardMeaningfulUseConfig {
	uint64_t baseXp = 10;
	uint64_t additionalTargetBonus = 2;
	uint16_t bonusTargetCap = 3;
};

struct WizardSpellEffectConfig {
	double masteryMaxPotencyBonus = 0.15;
	double controlMaxPotencyBonus = 0.10;
	double maxCombinedPotencyBonus = 0.20;
};

struct WizardBrewingConfig {
	uint16_t defaultIngredientQuality = 50;
	uint64_t xpPerValidBrew = 10;
};

struct WizardPotionQualityConfig {
	double ingredientWeight = 0.50;
	double controlMaxBonus = 15.0;
	double masteryMaxBonus = 15.0;
	uint16_t min = 0;
	uint16_t max = 100;
};

struct WizardPotionEffectConfig {
	double qualityMaxBonus = 0.15;
	double controlMaxBonus = 0.05;
	double masteryMaxBonus = 0.10;
	double linkedSpellMaxBonus = 0.05;
	double maxCombinedBonus = 0.25;
};

struct WizardGlobalSkillXpConfig {
	uint64_t combatPowerBaseXp = 12;
	uint64_t combatPowerPerExtraTarget = 3;
	uint64_t combatControlBaseXp = 8;
	uint64_t combatSkillBaseXp = 10;
	double pvpBonusMultiplier = 1.5;
	uint64_t brewingControlXp = 12;
	uint64_t discoveryReadingKnowledgeXp = 40;
	uint64_t discoveryExplorationKnowledgeXp = 30;
	uint64_t learnSpellKnowledgeXp = 60;
	uint64_t learnRecipeKnowledgeXp = 40;
};

struct WizardAffinityBonusConfig {
	double powerXpMultiplier = 1.0;
	double controlXpMultiplier = 1.0;
	double knowledgeXpMultiplier = 1.0;
	double combatXpMultiplier = 1.0;
	double spellMasteryXpMultiplier = 1.0;
	double brewingXpMultiplier = 1.0;
	double spellPotencyBonus = 0.0;
	double manaReductionBonus = 0.0;
	double castTimeReductionBonus = 0.0;
	double potionQualityBonus = 0.0;
};

struct WizardAffinitiesConfig {
	WizardAffinityBonusConfig archmage { 1.0, 1.10, 1.20, 1.0, 1.0, 1.0, 0.02, 0.03, 0.0, 0.0 };
	WizardAffinityBonusConfig overlord { 1.25, 1.0, 1.0, 1.0, 1.0, 1.0, 0.05, 0.0, 0.0, 0.0 };
	WizardAffinityBonusConfig alchemist { 1.0, 1.20, 1.0, 1.0, 1.0, 1.25, 0.0, 0.0, 0.0, 5.0 };
	WizardAffinityBonusConfig duelist { 1.0, 1.0, 1.0, 1.25, 1.15, 1.0, 0.0, 0.0, 0.05, 0.0 };
};

struct WizardProgressionConfigData {
	WizardSkillLimits skills;
	WizardManaConfig mana;
	WizardRecoveryConfig recovery;
	WizardCastConfig cast;
	WizardValueLimits knowledge;
	WizardMasteryCurveConfig spellMastery;
	WizardMeaningfulUseConfig meaningfulUse;
	WizardSpellEffectConfig spellEffect;
	WizardValueLimits recipeKnowledge;
	WizardMasteryCurveConfig brewingMastery;
	WizardBrewingConfig brewing;
	WizardPotionQualityConfig potionQuality;
	WizardPotionEffectConfig potionEffect;
	WizardMasteryCurveConfig globalSkillCurve {
		{ 1, 100 },
		{
			{ 20, 100 },
			{ 50, 250 },
			{ 80, 600 },
			{ 95, 1500 },
			{ 100, 3000 },
		}
	};
	WizardGlobalSkillXpConfig globalSkillXp;
	WizardAffinitiesConfig affinities;
};

class WizardProgressionConfig {
public:
	static WizardProgressionConfig &getInstance();

	bool load(const std::string &path, std::string &error);
	[[nodiscard]] const WizardProgressionConfigData &get() const;
	[[nodiscard]] bool isLoaded() const;

private:
	WizardProgressionConfigData data;
	bool loaded = false;
};

constexpr auto g_wizardProgression = WizardProgressionConfig::getInstance;
