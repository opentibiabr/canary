#include "wizard/progression/wizard_skill_progression_system.hpp"

#include "creatures/players/player.hpp"
#include "wizard/progression/wizard_mastery_curve.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
#endif

namespace {
	const WizardAffinityBonusConfig kNeutralAffinityBonus {};

	uint64_t scaleXp(const uint64_t baseXp, const double multiplier) {
		if (baseXp == 0) {
			return 0;
		}
		const double scaled = std::floor(static_cast<double>(baseXp) * std::max(1.0, multiplier));
		return std::max<uint64_t>(1, static_cast<uint64_t>(scaled));
	}
}

uint64_t WizardSkillProgressionSystem::calculateThreshold(const uint16_t level) {
	return WizardMasteryCurve::calculateThreshold(level, g_wizardProgression().get().globalSkillCurve);
}

uint16_t WizardSkillProgressionSystem::calculateLevel(const uint64_t xp) {
	return WizardMasteryCurve::calculateLevel(xp, g_wizardProgression().get().globalSkillCurve);
}

const WizardAffinityBonusConfig &WizardSkillProgressionSystem::getAffinityBonus(const WizardAffinity affinity) {
	const auto &affinities = g_wizardProgression().get().affinities;
	switch (affinity) {
		case WizardAffinity::ARCHMAGE:
			return affinities.archmage;
		case WizardAffinity::OVERLORD:
			return affinities.overlord;
		case WizardAffinity::ALCHEMIST:
			return affinities.alchemist;
		case WizardAffinity::DUELIST:
			return affinities.duelist;
		case WizardAffinity::NONE:
		default:
			return kNeutralAffinityBonus;
	}
}

double WizardSkillProgressionSystem::getSkillXpMultiplier(const WizardAffinity affinity, const WizardSkill skill) {
	const auto &bonus = getAffinityBonus(affinity);
	switch (skill) {
		case WizardSkill::MAGICAL_POWER:
			return bonus.powerXpMultiplier;
		case WizardSkill::MAGICAL_CONTROL:
			return bonus.controlXpMultiplier;
		case WizardSkill::MAGICAL_KNOWLEDGE:
			return bonus.knowledgeXpMultiplier;
		case WizardSkill::SKILL_COMBAT:
			return bonus.combatXpMultiplier;
	}
	return 1.0;
}

WizardSkillGainResult WizardSkillProgressionSystem::addSkillXp(const std::shared_ptr<Player> &player, const WizardSkill skill, const uint64_t baseXp) {
	WizardSkillGainResult result;
	result.skill = skill;
	if (!player || baseXp == 0) {
		return result;
	}

	auto &skills = player->getMutableWizardSkills();
	result.oldLevel = skills.get(skill);
	const uint64_t granted = scaleXp(baseXp, getSkillXpMultiplier(skills.getAffinity(), skill));
	const auto &curve = g_wizardProgression().get().globalSkillCurve;
	const uint64_t maximumXp = WizardMasteryCurve::calculateThreshold(curve.limits.max, curve);
	const uint64_t currentXp = std::max(skills.getXp(skill), WizardMasteryCurve::calculateThreshold(result.oldLevel, curve));
	const uint64_t nextXp = granted > maximumXp - std::min(currentXp, maximumXp) ? maximumXp : currentXp + granted;
	const uint16_t nextLevel = WizardSkillSnapshot::normalize(WizardMasteryCurve::calculateLevel(nextXp, curve));

	skills.setXp(skill, nextXp);
	skills.set(skill, nextLevel);

	result.newLevel = skills.get(skill);
	result.xpGranted = granted;
	result.totalXp = nextXp;

	if (result.newLevel != result.oldLevel && (skill == WizardSkill::MAGICAL_POWER || skill == WizardSkill::MAGICAL_CONTROL)) {
		player->syncWizardMaxMana();
	}
	return result;
}

bool WizardSkillProgressionSystem::setSkillLevel(const std::shared_ptr<Player> &player, const WizardSkill skill, const int32_t level) {
	if (!player) {
		return false;
	}
	auto &skills = player->getMutableWizardSkills();
	skills.set(skill, level);
	const auto normalizedLevel = skills.get(skill);
	skills.setXp(skill, calculateThreshold(normalizedLevel));
	if (skill == WizardSkill::MAGICAL_POWER || skill == WizardSkill::MAGICAL_CONTROL) {
		player->syncWizardMaxMana();
	}
	return true;
}

bool WizardSkillProgressionSystem::setAffinity(const std::shared_ptr<Player> &player, const WizardAffinity affinity) {
	if (!player) {
		return false;
	}
	player->getMutableWizardSkills().setAffinity(affinity);
	return true;
}

void WizardSkillProgressionSystem::grantCombatExperience(const std::shared_ptr<Player> &player, const std::size_t affectedTargets, const std::size_t affectedPlayers) {
	if (!player || affectedTargets == 0) {
		return;
	}
	const auto &config = g_wizardProgression().get();
	const auto &xpConfig = config.globalSkillXp;
	const auto bonusTargets = std::min<std::size_t>(affectedTargets - 1, config.meaningfulUse.bonusTargetCap);
	const double pvpScale = affectedPlayers > 0 ? xpConfig.pvpBonusMultiplier : 1.0;

	const uint64_t powerXp = scaleXp(xpConfig.combatPowerBaseXp + bonusTargets * xpConfig.combatPowerPerExtraTarget, pvpScale);
	const uint64_t controlXp = xpConfig.combatControlBaseXp;
	const uint64_t combatXp = scaleXp(xpConfig.combatSkillBaseXp, pvpScale);

	(void)addSkillXp(player, WizardSkill::MAGICAL_POWER, powerXp);
	(void)addSkillXp(player, WizardSkill::MAGICAL_CONTROL, controlXp);
	(void)addSkillXp(player, WizardSkill::SKILL_COMBAT, combatXp);
}

void WizardSkillProgressionSystem::grantBrewingExperience(const std::shared_ptr<Player> &player) {
	if (!player) {
		return;
	}
	(void)addSkillXp(player, WizardSkill::MAGICAL_CONTROL, g_wizardProgression().get().globalSkillXp.brewingControlXp);
}

WizardSkillGainResult WizardSkillProgressionSystem::grantDiscoveryExperience(const std::shared_ptr<Player> &player, const WizardKnowledgeSource source, const uint64_t explicitXp) {
	if (!player) {
		return {};
	}
	const auto &xpConfig = g_wizardProgression().get().globalSkillXp;
	uint64_t xp = explicitXp;
	if (xp == 0) {
		if (source == WizardKnowledgeSource::READING) {
			xp = xpConfig.discoveryReadingKnowledgeXp;
		} else if (source == WizardKnowledgeSource::EXPLORATION) {
			xp = xpConfig.discoveryExplorationKnowledgeXp;
		}
	}
	return addSkillXp(player, WizardSkill::MAGICAL_KNOWLEDGE, xp);
}

WizardSkillGainResult WizardSkillProgressionSystem::grantLearningExperience(const std::shared_ptr<Player> &player, const bool isRecipe) {
	if (!player) {
		return {};
	}
	const auto &xpConfig = g_wizardProgression().get().globalSkillXp;
	const uint64_t xp = isRecipe ? xpConfig.learnRecipeKnowledgeXp : xpConfig.learnSpellKnowledgeXp;
	return addSkillXp(player, WizardSkill::MAGICAL_KNOWLEDGE, xp);
}
