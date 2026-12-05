#include "wizard/spells/wizard_spell_caster.hpp"

#include "creatures/combat/combat.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"
#include "wizard/combat/wizard_area_system.hpp"
#include "wizard/exhaustion/wizard_exhaustion_system.hpp"
#include "wizard/mana/wizard_mana_system.hpp"
#include "wizard/progression/wizard_progression_config.hpp"
#include "wizard/progression/wizard_mastery_system.hpp"
#include "wizard/progression/wizard_skill_progression_system.hpp"
#include "wizard/progression/wizard_spell_effect_scaling_system.hpp"
#include "wizard/spells/wizard_spell_registry.hpp"
#include "wizard/spells/wizard_targeting_validator.hpp"

#include <nlohmann/json.hpp>

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
#endif

namespace {
	std::string targetError(const WizardTargetValidationResult result) {
		switch (result) {
			case WizardTargetValidationResult::POSITION_REQUIRED:
				return "Choose a tile for this spell.";
			case WizardTargetValidationResult::INVALID_TILE:
				return "That tile is invalid.";
			case WizardTargetValidationResult::DIFFERENT_FLOOR:
				return "The target must be on the same floor.";
			case WizardTargetValidationResult::OUT_OF_RANGE:
				return "That tile is out of range.";
			case WizardTargetValidationResult::LINE_OF_SIGHT_BLOCKED:
				return "The path to that tile is blocked.";
			case WizardTargetValidationResult::OK:
				return {};
		}
		return "Invalid target.";
	}

	CombatType_t combatTypeForElement(const WizardElement element) {
		switch (element) {
			case WizardElement::FIRE:
				return COMBAT_FIREDAMAGE;
			case WizardElement::ICE:
				return COMBAT_ICEDAMAGE;
			case WizardElement::EARTH:
				return COMBAT_EARTHDAMAGE;
			case WizardElement::DARK:
				return COMBAT_DEATHDAMAGE;
			case WizardElement::LIGHT:
				return COMBAT_HOLYDAMAGE;
			case WizardElement::AIR:
			case WizardElement::ARCANE:
				return COMBAT_ENERGYDAMAGE;
		}
		return COMBAT_ENERGYDAMAGE;
	}

	int32_t calculateDamage(const WizardSpellDefinition &spell, const uint16_t magicalPower, const uint16_t magicalControl, const uint16_t skillCombat, const uint16_t mastery, const WizardAffinity affinity) {
		const double powerScale = 0.5 + static_cast<double>(std::clamp<uint16_t>(magicalPower, 1, 100)) / 200.0;
		const auto &effectConfig = g_wizardProgression().get().spellEffect;
		const auto &affinityBonus = WizardSkillProgressionSystem::getAffinityBonus(affinity);
		const double affinityPotencyScale = 1.0 + std::max(0.0, affinityBonus.spellPotencyBonus);
		const int32_t maximum = std::max(1, static_cast<int32_t>(std::floor(static_cast<double>(WizardSpellEffectScalingSystem::scalePotency(static_cast<int32_t>(std::floor(static_cast<double>(spell.maxPower) * powerScale)), magicalControl, mastery, effectConfig)) * affinityPotencyScale)));
		const int32_t rawMinimum = std::max(1, static_cast<int32_t>(std::floor(static_cast<double>(WizardSpellEffectScalingSystem::scalePotency(static_cast<int32_t>(std::floor(static_cast<double>(spell.minPower) * powerScale)), magicalControl, mastery, effectConfig)) * affinityPotencyScale)));
		const double stability = (static_cast<double>(std::clamp<uint16_t>(skillCombat, 1, 100)) + static_cast<double>(std::clamp<uint16_t>(mastery, 0, 100))) / 400.0;
		const int32_t minimum = std::min(maximum, rawMinimum + static_cast<int32_t>(std::floor(static_cast<double>(maximum - rawMinimum) * stability)));
		return normal_random(minimum, maximum);
	}

	uint32_t applyAffinityManaReduction(const uint32_t manaCost, const WizardAffinity affinity) {
		const auto &affinityBonus = WizardSkillProgressionSystem::getAffinityBonus(affinity);
		if (affinityBonus.manaReductionBonus <= 0.0) {
			return manaCost;
		}
		return std::max<uint32_t>(1, static_cast<uint32_t>(std::ceil(static_cast<double>(manaCost) * (1.0 - std::min(0.25, affinityBonus.manaReductionBonus)))));
	}

	uint32_t applyAffinityCastTimeReduction(const uint32_t castTimeMs, const WizardAffinity affinity) {
		const auto &affinityBonus = WizardSkillProgressionSystem::getAffinityBonus(affinity);
		if (castTimeMs == 0 || affinityBonus.castTimeReductionBonus <= 0.0) {
			return castTimeMs;
		}
		return static_cast<uint32_t>(std::ceil(static_cast<double>(castTimeMs) * (1.0 - std::min(0.25, affinityBonus.castTimeReductionBonus))));
	}

	bool cannotCast(const std::shared_ptr<Player> &player) {
		return player->isRemoved() || player->getHealth() <= 0 || player->hasFlag(PlayerFlags_t::CannotUseSpells)
			|| player->hasCondition(CONDITION_FEARED) || player->hasCondition(CONDITION_PACIFIED);
	}

	bool offensiveCastBlockedByProtectionZone(const std::shared_ptr<Player> &player, const WizardSpellDefinition &spell) {
		return spell.category == WizardSpellCategory::OFFENSIVE
			&& !player->hasFlag(PlayerFlags_t::IgnoreProtectionZone)
			&& player->getZoneType() == ZONE_PROTECTION;
	}

	bool hasEnoughMana(const std::shared_ptr<Player> &player, const uint32_t manaCost) {
		return player->hasFlag(PlayerFlags_t::HasInfiniteMana) || player->getMana() >= manaCost;
	}

	WizardTargetValidationResult validateTarget(
		const std::shared_ptr<Player> &player,
		const WizardSpellDefinition &spell,
		const Position &resolvedTarget,
		const std::optional<Position> &requestedTarget
	) {
		const auto tile = g_game().map.getTile(resolvedTarget);
		const bool lineOfSightClear = !spell.requiresLineOfSight || g_game().canThrowObjectTo(player->getPosition(), resolvedTarget, SightLine_CheckSightLineAndFloor, spell.range, spell.range);
		return WizardTargetingValidator::validate(
			spell.targetType,
			player->getPosition(),
			requestedTarget,
			spell.range,
			tile != nullptr,
			spell.requiresLineOfSight,
			lineOfSightClear
		);
	}
}

std::optional<WizardCastRequest> WizardSpellCaster::parseCastRequest(const std::string &buffer, std::string &error) {
	try {
		const auto request = nlohmann::json::parse(buffer);
		if (!request.is_object() || request.size() != 4
		    || !request.contains("spellId") || !request.contains("x")
		    || !request.contains("y") || !request.contains("z")) {
			error = "request must contain only spellId, x, y, and z";
			return std::nullopt;
		}
		const auto validUnsigned = [&request](const char* field, const uint64_t maximum) {
			return request.at(field).is_number_unsigned() && request.at(field).get<uint64_t>() <= maximum;
		};
		if (!validUnsigned("spellId", std::numeric_limits<uint32_t>::max())
		    || !validUnsigned("x", std::numeric_limits<uint16_t>::max())
		    || !validUnsigned("y", std::numeric_limits<uint16_t>::max())
		    || !validUnsigned("z", std::numeric_limits<uint8_t>::max())) {
			error = "spellId or position is outside the unsigned protocol range";
			return std::nullopt;
		}
		WizardCastRequest castRequest;
		castRequest.spellId = request.at("spellId").get<uint32_t>();
		castRequest.targetPosition = Position {
			request.at("x").get<uint16_t>(),
			request.at("y").get<uint16_t>(),
			request.at("z").get<uint8_t>()
		};
		return castRequest;
	} catch (const std::exception &exception) {
		error = exception.what();
		return std::nullopt;
	}
}

bool WizardSpellCaster::handleExtendedOpcode(const std::shared_ptr<Player> &player, const std::string &buffer) {
	std::string error;
	const auto request = parseCastRequest(buffer, error);
	if (!request) {
		g_logger().warn("[WizardMagic] Invalid cast request from player {}: {}", player ? player->getName() : "unknown", error);
		if (player) {
			sendFailure(player, "Invalid wizard cast request.");
		}
		return false;
	}
	return cast(player, request->spellId, request->targetPosition);
}

bool WizardSpellCaster::cast(const std::shared_ptr<Player> &player, const uint32_t spellId, const std::optional<Position> &targetPosition) {
	if (!player) {
		return false;
	}
	const auto* spell = g_wizardSpells().getById(spellId);
	if (!spell) {
		sendFailure(player, "Unknown wizard spell.");
		return false;
	}
	if (!player->hasLearnedWizardSpell(spellId)) {
		sendFailure(player, "You have not learned this spell.");
		return false;
	}
	const auto* progress = player->getWizardSpellProgress(spellId);
	if (!progress) {
		return false;
	}

	const Position resolvedTarget = spell->targetType == WizardTargetType::SELF ? player->getPosition() : targetPosition.value_or(Position {});
	const auto tile = g_game().map.getTile(resolvedTarget);
	const auto targetResult = validateTarget(player, *spell, resolvedTarget, targetPosition);
	if (targetResult != WizardTargetValidationResult::OK) {
		sendFailure(player, targetError(targetResult));
		return false;
	}
	if (cannotCast(player)) {
		sendFailure(player, "You cannot cast right now.");
		return false;
	}
	if (offensiveCastBlockedByProtectionZone(player, *spell)) {
		sendFailure(player, "You cannot cast an offensive spell from a protection zone.");
		return false;
	}

	const auto now = OTSYS_TIME();
	if (player->getWizardRecoveryUntil() > now) {
		sendFailure(player, "You are still recovering from the previous spell.");
		return false;
	}
	if (player->getWizardCooldownUntil(spellId) > now) {
		sendFailure(player, "This spell is still on cooldown.");
		return false;
	}
	const auto &config = g_wizardProgression().get();
	const auto affinity = player->getWizardSkills().getAffinity();
	const uint32_t manaCost = applyAffinityManaReduction(WizardManaSystem::calculateSpellManaCost(spell->manaCost, player->getWizardSkills().getMagicalControl(), progress->mastery, config.mana), affinity);
	if (!hasEnoughMana(player, manaCost)) {
		sendFailure(player, "You do not have enough mana.");
		return false;
	}
	if (Combat::canDoCombat(player, tile, spell->category == WizardSpellCategory::OFFENSIVE) != RETURNVALUE_NOERROR) {
		sendFailure(player, "You cannot use that spell on this tile.");
		return false;
	}

	const uint32_t castTime = applyAffinityCastTimeReduction(WizardExhaustionSystem::calculateCastTime(spell->castTimeMs, player->getWizardSkills().getSkillCombat(), progress->mastery, config.cast), affinity);
	player->setWizardRecoveryUntil(now + castTime);
	if (castTime == 0) {
		executeCast(player->getID(), spellId, resolvedTarget);
	} else {
		g_dispatcher().scheduleEvent(
			castTime, [playerId = player->getID(), spellId, resolvedTarget] {
				WizardSpellCaster::executeCast(playerId, spellId, resolvedTarget);
			},
			"WizardSpellCaster::executeCast"
		);
	}
	return true;
}

void WizardSpellCaster::executeCast(const uint32_t playerId, const uint32_t spellId, const Position targetPosition) {
	const auto player = g_game().getPlayerByID(playerId);
	const auto* spell = g_wizardSpells().getById(spellId);
	if (!player || !spell || player->isRemoved() || player->getHealth() <= 0) {
		return;
	}
	const auto abortCast = [&player](const std::string &message) {
		sendFailure(player, message);
		player->setWizardRecoveryUntil(0);
	};
	if (cannotCast(player)) {
		abortCast("You cannot cast right now.");
		return;
	}
	if (offensiveCastBlockedByProtectionZone(player, *spell)) {
		abortCast("You cannot cast an offensive spell from a protection zone.");
		return;
	}

	const Position resolvedTarget = spell->targetType == WizardTargetType::SELF ? player->getPosition() : targetPosition;
	const auto requestedTarget = std::optional<Position> { resolvedTarget };
	const auto targetResult = validateTarget(player, *spell, resolvedTarget, requestedTarget);
	if (targetResult != WizardTargetValidationResult::OK) {
		abortCast(targetError(targetResult));
		return;
	}
	const auto tile = g_game().map.getTile(resolvedTarget);
	if (Combat::canDoCombat(player, tile, spell->category == WizardSpellCategory::OFFENSIVE) != RETURNVALUE_NOERROR) {
		abortCast("You cannot use that spell on this tile.");
		return;
	}

	auto &progress = player->getOrCreateWizardSpellProgress(spellId);
	const auto &config = g_wizardProgression().get();
	const uint32_t manaCost = applyAffinityManaReduction(WizardManaSystem::calculateSpellManaCost(spell->manaCost, player->getWizardSkills().getMagicalControl(), progress.mastery, config.mana), player->getWizardSkills().getAffinity());
	if (!hasEnoughMana(player, manaCost)) {
		abortCast("The spell failed because your mana changed during casting.");
		return;
	}

	player->changeMana(-static_cast<int32_t>(manaCost));
	const auto now = OTSYS_TIME();
	player->setWizardRecoveryUntil(now + WizardExhaustionSystem::calculateRecovery(spell->recoveryTimeMs, player->getWizardSkills().getMagicalControl(), progress.mastery, config.recovery));
	player->setWizardCooldownUntil(spellId, now + spell->cooldownMs);
	++progress.uses;

	if (spell->projectile.visualEffect != 0) {
		g_game().addDistanceEffect(player->getPosition(), resolvedTarget, spell->projectile.visualEffect, player);
	}
	const auto power = player->getWizardSkills().getMagicalPower();
	const auto control = player->getWizardSkills().getMagicalControl();
	const auto combat = player->getWizardSkills().getSkillCombat();
	const auto mastery = progress.mastery;
	const auto direction = player->getDirection();
	if (spell->projectile.travelTimeMs == 0) {
		impact(playerId, spellId, resolvedTarget, direction, power, control, combat, mastery);
	} else {
		g_dispatcher().scheduleEvent(
			spell->projectile.travelTimeMs, [playerId, spellId, resolvedTarget, direction, power, control, combat, mastery] {
				WizardSpellCaster::impact(playerId, spellId, resolvedTarget, direction, power, control, combat, mastery);
			},
			"WizardSpellCaster::impact"
		);
	}
}

void WizardSpellCaster::impact(const uint32_t playerId, const uint32_t spellId, const Position targetPosition, const Direction direction, const uint16_t magicalPower, const uint16_t magicalControl, const uint16_t skillCombat, const uint16_t mastery) {
	const auto player = g_game().getPlayerByID(playerId);
	const auto* spell = g_wizardSpells().getById(spellId);
	if (!player || !spell || spell->category != WizardSpellCategory::OFFENSIVE) {
		return;
	}
	CombatParams combatParams;
	combatParams.combatType = combatTypeForElement(spell->element);
	combatParams.origin = ORIGIN_SPELL;
	combatParams.aggressive = true;
	combatParams.areaCombat = true;

	const auto affectedTargets = collectImpactTargets(player, *spell, targetPosition, direction, magicalPower);
	const auto affected = affectedTargets.size();
	const auto affinity = player->getWizardSkills().getAffinity();
	std::size_t effectivelyAffected = 0;
	std::size_t effectivelyAffectedPlayers = 0;
	for (const auto &target : affectedTargets) {
		CombatDamage damage;
		damage.origin = ORIGIN_SPELL;
		damage.primary.type = combatParams.combatType;
		damage.primary.value = -calculateDamage(*spell, magicalPower, magicalControl, skillCombat, mastery, affinity);
		setAffectedCount(damage, affected);
		damage.instantSpellName = spell->name;
		const auto healthBefore = target->getHealth();
		Combat::doCombatHealth(player, target, damage, combatParams);
		if (target->getHealth() != healthBefore) {
			++effectivelyAffected;
			if (target->getPlayer()) {
				++effectivelyAffectedPlayers;
			}
		}
	}
	if (effectivelyAffected > 0) {
		WizardMasterySystem::grantMeaningfulUse(player, spellId, effectivelyAffected);
		WizardSkillProgressionSystem::grantCombatExperience(player, effectivelyAffected, effectivelyAffectedPlayers);
	}
}

std::vector<std::shared_ptr<Creature>> WizardSpellCaster::collectImpactTargets(const std::shared_ptr<Player> &player, const WizardSpellDefinition &spell, const Position targetPosition, const Direction direction, const uint16_t magicalPower) {
	CombatParams combatParams;
	combatParams.combatType = combatTypeForElement(spell.element);
	combatParams.origin = ORIGIN_SPELL;
	combatParams.aggressive = true;
	combatParams.areaCombat = true;

	for (const auto &position : WizardAreaSystem::resolve(spell.area, targetPosition, magicalPower, direction)) {
		const auto tile = g_game().map.getTile(position);
		if (!tile || Combat::canDoCombat(player, tile, true) != RETURNVALUE_NOERROR) {
			continue;
		}
		if (spell.impactEffect != 0) {
			g_game().addMagicEffect(position, spell.impactEffect, player);
		}
	}

	std::vector<std::shared_ptr<Creature>> affectedTargets;
	for (const auto &target : resolveImpactOccupants(spell, targetPosition, direction, magicalPower)) {
		const auto tile = target ? target->getTile() : nullptr;
		if (!target || target == player || !tile
		    || Combat::canDoCombat(player, tile, true) != RETURNVALUE_NOERROR
		    || !Combat::canDoCombatTarget(player, target, combatParams)) {
			continue;
		}
		affectedTargets.emplace_back(target);
	}
	return affectedTargets;
}

std::vector<std::shared_ptr<Creature>> WizardSpellCaster::resolveImpactOccupants(const WizardSpellDefinition &spell, const Position targetPosition, const Direction direction, const uint16_t magicalPower) {
	std::vector<std::shared_ptr<Creature>> occupants;
	for (const auto &position : WizardAreaSystem::resolve(spell.area, targetPosition, magicalPower, direction)) {
		const auto tile = g_game().map.getTile(position);
		const auto* creatures = tile ? tile->getCreatures() : nullptr;
		if (!creatures) {
			continue;
		}
		occupants.insert(occupants.end(), creatures->begin(), creatures->end());
	}
	return occupants;
}

void WizardSpellCaster::setAffectedCount(CombatDamage &damage, const std::size_t affected) {
	damage.affected = static_cast<int>(affected);
}

void WizardSpellCaster::sendFailure(const std::shared_ptr<Player> &player, const std::string &message) {
	player->sendCancelMessage(message);
}
