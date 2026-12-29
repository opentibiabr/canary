/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/combat.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <unordered_map>
	#include <unordered_set>
#endif

#include "config/configmanager.hpp"
#include "creatures/conditions/attributes.hpp"
#include "creatures/conditions/damage.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/party.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/components/pvp/expert_pvp.hpp"
#include "creatures/players/components/weapon_proficiency.hpp"
#include "creatures/players/components/weapon_proficiency_homing.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "io/iobestiary.hpp"
#include "kv/kv.hpp"
#include "io/ioprey.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "items/weapons/weapons.hpp"
#include "lib/metrics/metrics.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/creature/events.hpp"
#include "map/spectators.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/components/wheel/wheel_definitions.hpp"

namespace {
	std::shared_ptr<Player> getExpertPvpActorPlayer(const std::shared_ptr<Creature> &actor) {
		if (!actor) {
			return nullptr;
		}

		if (const auto &player = actor->getPlayer()) {
			return player;
		}

		const auto &master = actor->getMaster();
		return master ? master->getPlayer() : nullptr;
	}

	ExpertPvpActionKind getExpertPvpTargetActionKind(const CombatParams &params) {
		switch (params.origin) {
			case ORIGIN_MELEE:
			case ORIGIN_RANGED:
			case ORIGIN_FIST:
			case ORIGIN_WEAPON_PROFICIENCY:
				return ExpertPvpActionKind::DirectAttack;
			default:
				return ExpertPvpActionKind::RuneTarget;
		}
	}

	ReturnValue getExpertPvpTargetReturnValue(const ExpertPvpDecision &decision, const std::shared_ptr<Creature> &target) {
		if (!decision.handled || decision.allowed) {
			return RETURNVALUE_NOERROR;
		}

		return target && target->getPlayer() ? RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER : RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
	}

	ReturnValue getExpertPvpCombatReturnValue(ExpertPvpActionKind actionKind, const std::shared_ptr<Creature> &actor, const std::shared_ptr<Creature> &target, bool selecting = false) {
		if (!target || !ExpertPvp::isEnabled() || !Combat::isPlayerCombat(target)) {
			return RETURNVALUE_NOERROR;
		}

		const auto actorPlayer = getExpertPvpActorPlayer(actor);
		if (!actorPlayer) {
			return RETURNVALUE_NOERROR;
		}

		auto relation = ExpertPvp::classifyRelation(actorPlayer, target);
		if (selecting && !actorPlayer->hasSecureMode()) {
			relation.facts.explicitTarget = true;
		}
		const auto decision = ExpertPvp::evaluateCombatAction(actionKind, relation.facts);
		return getExpertPvpTargetReturnValue(decision, target);
	}

	void applyExpertPvpCombatSideEffects(ExpertPvpActionKind actionKind, const std::shared_ptr<Creature> &actor, const std::shared_ptr<Creature> &target) {
		if (!target || !ExpertPvp::isEnabled() || !Combat::isPlayerCombat(target)) {
			return;
		}

		const auto actorPlayer = getExpertPvpActorPlayer(actor);
		if (!actorPlayer) {
			return;
		}

		const auto relation = ExpertPvp::classifyRelation(actorPlayer, target);
		const auto decision = ExpertPvp::evaluateCombatAction(actionKind, relation.facts);
		ExpertPvp::applyCombatSideEffects(decision, relation.facts);
	}

	bool canDoCombatWithExpertPvp(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, bool aggressive, ExpertPvpActionKind actionKind) {
		if (Combat::canDoCombat(caster, target, aggressive) != RETURNVALUE_NOERROR) {
			return false;
		}

		return getExpertPvpCombatReturnValue(actionKind, caster, target) == RETURNVALUE_NOERROR;
	}

	bool applyExpertPvpFieldDamage(const std::shared_ptr<MagicField> &field, const std::shared_ptr<Condition> &condition, const std::shared_ptr<Creature> &creature) {
		if (!field || !condition || !creature || !Combat::isPlayerCombat(creature) || !ExpertPvp::isEnabled()) {
			return false;
		}

		const auto fieldContext = ExpertPvp::getFieldContext(field);
		const auto relation = ExpertPvp::classifyFieldRelation(fieldContext, creature);
		const auto decision = ExpertPvp::evaluateFieldDamage(fieldContext, relation.facts);
		if (!decision.handled) {
			return false;
		}

		const auto owner = g_game().getPlayerByGUID(fieldContext.ownerGuid);
		const auto victim = getExpertPvpActorPlayer(creature);
		if (!decision.applyDamage || !victim || victim->getGUID() == fieldContext.ownerGuid) {
			return true;
		}

		// Offline owners use the cast snapshot without live combat side effects.
		if (owner) {
			if (Combat::isProtected(owner, victim) || Combat::canDoCombat(owner, creature, true) != RETURNVALUE_NOERROR) {
				return true;
			}
			const auto combatDecision = ExpertPvp::evaluateCombatAction(fieldContext.ownerMode, ExpertPvpActionKind::FieldDamage, relation.facts);
			ExpertPvp::applyCombatSideEffects(combatDecision, relation.facts);
		} else if (victim->getLevel() < static_cast<uint32_t>(g_configManager().getNumber(PROTECTION_LEVEL)) || (victim->getVocationId() == VOCATION_NONE && !victim->getVocation()->canCombat())) {
			// The protection of the victim does not depend on the owner being online.
			return true;
		}

		if (decision.setConditionOwner) {
			condition->setParam(CONDITION_PARAM_OWNER, decision.conditionOwnerGuid);
		}

		creature->addCondition(condition);
		return true;
	}

	void applyWeaponProficiencyThresholdDamage(const std::shared_ptr<Player> &attacker, const std::shared_ptr<Creature> &target, CombatDamage &damage) {
		if (!attacker || !target || target->getMaxHealth() <= 0) {
			return;
		}

		const int64_t targetHealth = target->getHealth();
		const int64_t targetMaxHealth = target->getMaxHealth();
		double bonus = 0.0;
		if (targetHealth * 100 > targetMaxHealth * 95) {
			bonus = attacker->weaponProficiency().getStat(WeaponProficiencyBonus_t::ALPHA_STRIKE_EXTRA_DAMAGE);
		} else if (targetHealth * 100 < targetMaxHealth * 30) {
			bonus = attacker->weaponProficiency().getStat(WeaponProficiencyBonus_t::OMEGA_STRIKE_EXTRA_DAMAGE);
		}

		if (bonus <= 0.0) {
			return;
		}

		const double multiplier = 1.0 + bonus;
		auto applyBonus = [multiplier](auto &component) {
			if (component.type == COMBAT_NONE || component.type == COMBAT_HEALING || component.value >= 0) {
				return;
			}
			component.value = static_cast<int32_t>(std::round(static_cast<double>(component.value) * multiplier));
		};

		applyBonus(damage.primary);
		applyBonus(damage.secondary);
	}

	std::shared_ptr<Player> getSharedConservationTarget(const std::shared_ptr<Player> &caster, const std::shared_ptr<Player> &originalTarget) {
		if (!caster || !originalTarget || !caster->isStanceActive(309)) {
			return nullptr;
		}

		const auto &party = caster->getParty();
		if (!party) {
			return nullptr;
		}

		std::shared_ptr<Player> selectedTarget;
		const bool casterInProtectionZone = caster->getZoneType() == ZONE_PROTECTION;
		for (const auto &partyMember : party->getPlayers()) {
			if (!partyMember || partyMember == originalTarget || partyMember->isRemoved() || partyMember->isDead() || partyMember->getHealth() >= partyMember->getMaxHealth()) {
				continue;
			}

			if ((partyMember->getZoneType() == ZONE_PROTECTION) != casterInProtectionZone) {
				continue;
			}

			if (!Position::areInRange<MAP_MAX_CLIENT_VIEW_PORT_X, MAP_MAX_CLIENT_VIEW_PORT_Y, 0>(caster->getPosition(), partyMember->getPosition())) {
				continue;
			}

			if (!selectedTarget || partyMember->getHealth() < selectedTarget->getHealth()) {
				selectedTarget = partyMember;
			}
		}

		return selectedTarget;
	}
}

int32_t Combat::getLevelFormula(const std::shared_ptr<Player> &player, const std::shared_ptr<Spell> &wheelSpell, const CombatDamage &damage) const {
	if (!player) {
		return 0;
	}

	uint32_t magicLevelSkill = player->getMagicLevel();
	// Wheel of destiny - Runic Mastery
	if (player->wheel().getInstant("Runic Mastery") && wheelSpell && damage.instantSpellName.empty() && uniform_random(1, 100) <= 25) {
		const auto conjuringSpell = g_spells().getInstantSpellByName(damage.runeSpellName);
		if (conjuringSpell && conjuringSpell != wheelSpell) {
			uint32_t castResult = conjuringSpell->canCast(player) ? 20 : 10;
			magicLevelSkill += magicLevelSkill * castResult / 100;
		}
	}

	int32_t levelFormula = player->getLevel() * 2 + (magicLevelSkill + player->getSpecializedMagicLevel(damage.primary.type, true)) * 3;
	return levelFormula;
}

CombatDamage Combat::getCombatDamage(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target, ElementalSpellCastSnapshot elementalSpellCast) const {
	CombatDamage damage;
	damage.origin = params.origin;
	damage.suppressCharms = params.suppressCharms;
	damage.primary.type = params.combatType;

	// If the caster is a player and their vocation is "Monk" (CipSoft style),
	// and the spell isn't a healing spell, try applying the elementalBond from the equipped weapon if it exists and is valid.
	const auto &casterPlayer = creature ? creature->getPlayer() : nullptr;
	if (casterPlayer && casterPlayer->getPlayerVocationEnum() == VOCATION_MONK_CIP && !instantSpellName.empty() && params.combatType != COMBAT_HEALING) {
		const auto &weapon = casterPlayer->getWeapon(true);
		if (weapon) {
			CombatType_t bond = Item::items[weapon->getID()].elementalBond;
			if (bond != COMBAT_NONE) {
				damage.primary.type = bond;
			} else {
				damage.primary.type = params.combatType;
			}
		} else {
			damage.primary.type = params.combatType;
		}
	}

	damage.instantSpellName = instantSpellName;
	damage.runeSpellName = runeSpellName;
	if (elementalSpellCast.appliesTo(params.combatType)) {
		damage.primary.type = elementalSpellCast.resolvedType;
		damage.damageMultiplier += elementalSpellCast.damageMultiplier;
		damage.criticalChance += elementalSpellCast.criticalChance;
		damage.criticalDamage += elementalSpellCast.criticalDamage;
		damage.elementalSpellCast = elementalSpellCast;
	}
	// Wheel of destiny
	const auto &wheelSpell = casterPlayer ? casterPlayer->wheel().getCombatDataSpell(damage) : nullptr;
	// End
	if (formulaType == COMBAT_FORMULA_DAMAGE) {
		damage.primary.value = normal_random(
			static_cast<int32_t>(mina),
			static_cast<int32_t>(maxa)
		);
	} else if (creature) {
		int32_t min, max;
		if (creature->getCombatValues(min, max)) {
			damage.primary.value = normal_random(min, max);
		} else if (const auto &player = creature->getPlayer()) {
			if (params.valueCallback) {
				params.valueCallback->getMinMaxValues(player, damage, params.useCharges);
			} else if (formulaType == COMBAT_FORMULA_LEVELMAGIC) {
				int32_t levelFormula = getLevelFormula(player, wheelSpell, damage);
				damage.primary.value = normal_random(
					static_cast<int32_t>(levelFormula * mina + minb),
					static_cast<int32_t>(levelFormula * maxa + maxb)
				);
			} else if (formulaType == COMBAT_FORMULA_SKILL) {
				const auto &tool = player->getWeapon();
				const WeaponShared_ptr &weapon = g_weapons().getWeapon(tool);
				if (weapon) {
					damage.primary.value = normal_random(
						static_cast<int32_t>(minb),
						static_cast<int32_t>(weapon->getWeaponDamage(player, target, tool, true) * maxa + maxb)
					);

					damage.secondary.type = weapon->getElementType();
					damage.secondary.value = weapon->getElementDamage(player, target, tool);
					if (params.useCharges) {
						auto charges = tool->getAttribute<uint16_t>(ItemAttribute_t::CHARGES);
						if (charges != 0) {
							g_game().transformItem(tool, tool->getID(), charges - 1);
						}
					}
				} else {
					damage.primary.value = normal_random(
						static_cast<int32_t>(minb),
						static_cast<int32_t>(maxb)
					);
				}
			}
		}
		if (casterPlayer && wheelSpell) {
			if (wheelSpell->isInstant()) {
				wheelSpell->getCombatDataAugment(casterPlayer, damage);
			}
			casterPlayer->weaponProficiency().applySpellAugment(damage, wheelSpell->getSpellId());
		}
	}

	return damage;
}

void Combat::getCombatArea(const Position &centerPos, const Position &targetPos, const std::unique_ptr<AreaCombat> &area, std::vector<std::shared_ptr<Tile>> &list) {
	if (targetPos.z >= MAP_MAX_LAYERS) {
		return;
	}

	if (area) {
		area->getList(centerPos, targetPos, list, getDirectionTo(targetPos, centerPos));
	} else {
		list.emplace_back(g_game().map.getOrCreateTile(targetPos));
	}
}

CombatType_t Combat::ConditionToDamageType(ConditionType_t type) {
	switch (type) {
		case CONDITION_FIRE:
			return COMBAT_FIREDAMAGE;

		case CONDITION_ENERGY:
			return COMBAT_ENERGYDAMAGE;

		case CONDITION_BLEEDING:
			return COMBAT_PHYSICALDAMAGE;

		case CONDITION_DROWN:
			return COMBAT_DROWNDAMAGE;

		case CONDITION_POISON:
			return COMBAT_EARTHDAMAGE;

		case CONDITION_FREEZING:
			return COMBAT_ICEDAMAGE;

		case CONDITION_DAZZLED:
			return COMBAT_HOLYDAMAGE;

		case CONDITION_CURSED:
			return COMBAT_DEATHDAMAGE;

		default:
			break;
	}

	return COMBAT_NONE;
}

ConditionType_t Combat::DamageToConditionType(CombatType_t type) {
	switch (type) {
		case COMBAT_FIREDAMAGE:
			return CONDITION_FIRE;

		case COMBAT_ENERGYDAMAGE:
			return CONDITION_ENERGY;

		case COMBAT_DROWNDAMAGE:
			return CONDITION_DROWN;

		case COMBAT_EARTHDAMAGE:
			return CONDITION_POISON;

		case COMBAT_ICEDAMAGE:
			return CONDITION_FREEZING;

		case COMBAT_HOLYDAMAGE:
			return CONDITION_DAZZLED;

		case COMBAT_DEATHDAMAGE:
			return CONDITION_CURSED;

		case COMBAT_PHYSICALDAMAGE:
			return CONDITION_BLEEDING;

		default:
			return CONDITION_NONE;
	}
}

bool Combat::isPlayerCombat(const std::shared_ptr<Creature> &target) {
	if (target->getPlayer()) {
		return true;
	}

	if (target->isSummon() && target->getMaster()->getPlayer()) {
		return true;
	}

	return false;
}

ReturnValue Combat::canTargetCreature(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, bool selecting) {
	if (player == target) {
		return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
	}

	if (!player->hasFlag(PlayerFlags_t::IgnoreProtectionZone)) {
		// pz-zone
		if (player->getZoneType() == ZONE_PROTECTION) {
			return RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE;
		}

		if (target->getZoneType() == ZONE_PROTECTION) {
			return RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE;
		}

		// nopvp-zone
		if (isPlayerCombat(target)) {
			if (player->getZoneType() == ZONE_NOPVP) {
				return RETURNVALUE_ACTIONNOTPERMITTEDINANOPVPZONE;
			}

			if (target->getZoneType() == ZONE_NOPVP) {
				return RETURNVALUE_YOUMAYNOTATTACKAPERSONINPROTECTIONZONE;
			}
		}
	}

	if (player->hasFlag(PlayerFlags_t::CannotUseCombat) || !target->isAttackable()) {
		if (target->getPlayer()) {
			return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
		} else {
			return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
		}
	}

	if (target->getPlayer()) {
		if (isProtected(player, target->getPlayer())) {
			return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
		}
	}

	const auto expertPvpRet = getExpertPvpCombatReturnValue(ExpertPvpActionKind::DirectAttack, player, target, selecting);
	if (expertPvpRet != RETURNVALUE_NOERROR) {
		return expertPvpRet;
	}

	if (target->getPlayer()) {
		if (!ExpertPvp::isEnabled() && player->hasSecureMode() && !Combat::isInPvpZone(player, target) && player->getSkullClient(target->getPlayer()) == SKULL_NONE) {
			return RETURNVALUE_TURNSECUREMODETOATTACKUNMARKEDPLAYERS;
		}
	}

	return canDoCombat(player, target, true);
}

ReturnValue Combat::canDoCombat(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Tile> &tile, bool aggressive, bool ignoreCasterFloor) {
	if (!aggressive || !tile) {
		return RETURNVALUE_NOERROR;
	}

	if (tile->hasProperty(CONST_PROP_BLOCKPROJECTILE)) {
		bool canThrow = false;

		if (const auto fieldList = tile->getItemList()) {
			for (const auto &findfield : *fieldList) {
				if (findfield && (findfield->getID() == ITEM_MAGICWALL || findfield->getID() == ITEM_MAGICWALL_SAFE)) {
					canThrow = true;
					break;
				}
			}
		}

		if (!canThrow) {
			return RETURNVALUE_CANNOTTHROW;
		}
	}

	if (aggressive && tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
		return RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE;
	}

	if (tile->getTeleportItem()) {
		return RETURNVALUE_CANNOTTHROW;
	}

	if (caster) {
		if (!ignoreCasterFloor) {
			const Position &casterPosition = caster->getPosition();
			const Position &tilePosition = tile->getPosition();
			if (casterPosition.z < tilePosition.z) {
				return RETURNVALUE_FIRSTGODOWNSTAIRS;
			} else if (casterPosition.z > tilePosition.z) {
				return RETURNVALUE_FIRSTGOUPSTAIRS;
			}
		}

		if (const auto &player = caster->getPlayer()) {
			if (player->hasFlag(PlayerFlags_t::IgnoreProtectionZone)) {
				return RETURNVALUE_NOERROR;
			}
		}
	}
	ReturnValue ret = g_events().eventCreatureOnAreaCombat(caster, tile, aggressive);
	if (ret == RETURNVALUE_NOERROR) {
		ret = g_callbacks().dispatchReturnValue(EventCallback_t::creatureOnAreaCombat, caster, tile, aggressive);
	}
	return ret;
}

bool Combat::isInPvpZone(const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Creature> &target) {
	return attacker->getZoneType() == ZONE_PVP && target->getZoneType() == ZONE_PVP;
}

bool Combat::isProtected(const std::shared_ptr<Player> &attacker, const std::shared_ptr<Player> &target) {
	uint32_t protectionLevel = g_configManager().getNumber(PROTECTION_LEVEL);
	if (target->getLevel() < protectionLevel || attacker->getLevel() < protectionLevel) {
		return true;
	}

	if ((!attacker->getVocation()->canCombat() || !target->getVocation()->canCombat()) && (attacker->getVocationId() == VOCATION_NONE || target->getVocationId() == VOCATION_NONE)) {
		return true;
	}

	if (attacker->getSkull() == SKULL_BLACK && attacker->getSkullClient(target) == SKULL_NONE) {
		return true;
	}

	return false;
}

ReturnValue Combat::canDoCombat(const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Creature> &target, bool aggressive) {
	if (!aggressive) {
		return RETURNVALUE_NOERROR;
	}

	const auto &targetPlayer = target ? target->getPlayer() : nullptr;
	if (target) {
		const std::shared_ptr<Tile> &tile = target->getTile();
		if (tile->hasProperty(CONST_PROP_BLOCKPROJECTILE)) {
			return RETURNVALUE_NOTENOUGHROOM;
		}
		if (targetPlayer && tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
			const auto permittedOnPz = targetPlayer->hasPermittedConditionInPZ();
			return permittedOnPz ? RETURNVALUE_NOERROR : RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE;
		}
	}

	if (attacker) {
		const auto &attackerMaster = attacker->getMaster();
		const auto &masterAttackerPlayer = attackerMaster ? attackerMaster->getPlayer() : nullptr;
		const auto &masterAttackerMonster = attackerMaster ? attackerMaster->getMonster() : nullptr;
		const auto &attackerPlayer = attacker->getPlayer();
		const auto &attackerMonster = attacker->getMonster();
		const auto &targetMonster = target ? target->getMonster() : nullptr;
		const auto &targetMaster = target ? target->getMaster() : nullptr;
		const auto &targetMasterPlayer = targetMaster ? targetMaster->getPlayer() : nullptr;
		if (targetPlayer) {
			if (targetPlayer->hasFlag(PlayerFlags_t::CannotBeAttacked)) {
				return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
			}

			const auto &targetPlayerTile = targetPlayer->getTile();
			if (attackerPlayer) {
				if (attackerPlayer->hasFlag(PlayerFlags_t::CannotAttackPlayer)) {
					return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
				}

				if (isProtected(attackerPlayer, targetPlayer)) {
					return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
				}

				// nopvp-zone
				const auto &attackerTile = attackerPlayer->getTile();
				if (targetPlayerTile && targetPlayerTile->hasFlag(TILESTATE_NOPVPZONE)) {
					return RETURNVALUE_ACTIONNOTPERMITTEDINANOPVPZONE;
				} else if (attackerTile && attackerTile->hasFlag(TILESTATE_NOPVPZONE) && targetPlayerTile && !targetPlayerTile->hasFlag(TILESTATE_NOPVPZONE | TILESTATE_PROTECTIONZONE)) {
					return RETURNVALUE_ACTIONNOTPERMITTEDINANOPVPZONE;
				}

				if (attackerPlayer->getFaction() != FACTION_DEFAULT && attackerPlayer->getFaction() != FACTION_PLAYER && attackerPlayer->getFaction() == targetPlayer->getFaction()) {
					return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
				}
			}

			if (attackerMaster) {
				if (masterAttackerPlayer) {
					if (masterAttackerPlayer->hasFlag(PlayerFlags_t::CannotAttackPlayer)) {
						return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
					}

					if (targetPlayerTile && targetPlayerTile->hasFlag(TILESTATE_NOPVPZONE)) {
						return RETURNVALUE_ACTIONNOTPERMITTEDINANOPVPZONE;
					}

					if (isProtected(masterAttackerPlayer, targetPlayer)) {
						return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
					}
				}
			}

			if (attackerMonster && (!attackerMaster || masterAttackerMonster)) {
				if (attacker->getFaction() != FACTION_DEFAULT && !attackerMonster->isEnemyFaction(targetPlayer->getFaction())) {
					return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
				}
			}
		} else if (targetMonster) {
			const bool allowMonsterPerfTestFriendlyFire = attackerMonster && attacker != target
				&& !attacker->isSummon() && !target->isSummon()
				&& g_configManager().getBoolean(MONSTER_PERF_TEST_FRIENDLY_FIRE);
			if (!allowMonsterPerfTestFriendlyFire && attacker->getFaction() != FACTION_DEFAULT && attacker->getFaction() != FACTION_PLAYER && attackerMonster && !attackerMonster->isEnemyFaction(target->getFaction())) {
				return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
			}

			if (attackerPlayer) {
				if (attackerPlayer->hasFlag(PlayerFlags_t::CannotAttackMonster)) {
					return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
				}

				if (target->isSummon() && targetMasterPlayer && target->getZoneType() == ZONE_NOPVP) {
					return RETURNVALUE_ACTIONNOTPERMITTEDINANOPVPZONE;
				}
			} else if (attackerMonster && !allowMonsterPerfTestFriendlyFire) {
				if ((!targetMaster || !targetMasterPlayer) && attacker->getFaction() == FACTION_DEFAULT) {
					if (!attackerMaster || !masterAttackerPlayer) {
						return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
					}
				}
			}
		} else if (target && target->getNpc()) {
			return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
		}

		if (g_game().getWorldType() == WORLD_TYPE_NO_PVP) {
			if (attackerPlayer || masterAttackerPlayer) {
				if (targetPlayer) {
					if (!isInPvpZone(attacker, target)) {
						return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER;
					}
				}

				if (target && target->isSummon() && targetMasterPlayer) {
					if (!isInPvpZone(attacker, target)) {
						return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
					}
				}
			}
		}
	}
	ReturnValue ret = g_events().eventCreatureOnTargetCombat(attacker, target);
	if (ret == RETURNVALUE_NOERROR) {
		ret = g_callbacks().dispatchReturnValue(EventCallback_t::creatureOnTargetCombat, attacker, target);
	}
	return ret;
}

void Combat::setPlayerCombatValues(formulaType_t newFormulaType, double newMina, double newMinb, double newMaxa, double newMaxb) {
	this->formulaType = newFormulaType;
	this->mina = newMina;
	this->minb = newMinb;
	this->maxa = newMaxa;
	this->maxb = newMaxb;
}

void Combat::postCombatEffects(const std::shared_ptr<Creature> &caster, const Position &origin, const Position &pos) const {
	postCombatEffects(caster, origin, pos, params);
}

void Combat::setOrigin(CombatOrigin origin) {
	params.origin = origin;
}

bool Combat::setParam(CombatParam_t param, uint32_t value) {
	switch (param) {
		case COMBAT_PARAM_TYPE: {
			params.combatType = static_cast<CombatType_t>(value);
			return true;
		}

		case COMBAT_PARAM_EFFECT: {
			params.impactEffect = static_cast<uint16_t>(value);
			return true;
		}

		case COMBAT_PARAM_DISTANCEEFFECT: {
			params.distanceEffect = static_cast<uint16_t>(value);
			return true;
		}

		case COMBAT_PARAM_BLOCKARMOR: {
			params.blockedByArmor = (value != 0);
			return true;
		}

		case COMBAT_PARAM_BLOCKSHIELD: {
			params.blockedByShield = (value != 0);
			return true;
		}

		case COMBAT_PARAM_TARGETCASTERORTOPMOST: {
			params.targetCasterOrTopMost = (value != 0);
			return true;
		}

		case COMBAT_PARAM_CREATEITEM: {
			params.itemId = value;
			return true;
		}

		case COMBAT_PARAM_AGGRESSIVE: {
			params.aggressive = (value != 0);
			return true;
		}

		case COMBAT_PARAM_DISPEL: {
			params.dispelType = static_cast<ConditionType_t>(value);
			return true;
		}

		case COMBAT_PARAM_USECHARGES: {
			params.useCharges = (value != 0);
			return true;
		}

		case COMBAT_PARAM_IMPACTSOUND: {
			params.soundImpactEffect = static_cast<SoundEffect_t>(value);
			return true;
		}

		case COMBAT_PARAM_CASTSOUND: {
			params.soundCastEffect = static_cast<SoundEffect_t>(value);
			return true;
		}

		case COMBAT_PARAM_CHAIN_EFFECT: {
			params.chainEffect = static_cast<uint16_t>(value);
			return true;
		}

		case COMBAT_PARAM_SUPPRESSCHARMS: {
			params.suppressCharms = (value != 0);
			return true;
		}

		case COMBAT_PARAM_IGNORECASTERFLOOR: {
			params.ignoreCasterFloor = (value != 0);
			return true;
		}
	}
	return false;
}

void Combat::setArea(std::unique_ptr<AreaCombat> &newArea) {
	this->area = std::move(newArea);
}

bool Combat::hasArea() const {
	return area != nullptr;
}

void Combat::addCondition(const std::shared_ptr<Condition> &condition) {
	params.conditionList.emplace_back(condition);
}

bool Combat::setCallback(CallBackParam_t key) {
	switch (key) {
		case CALLBACK_PARAM_LEVELMAGICVALUE: {
			params.valueCallback = std::make_unique<ValueCallback>(COMBAT_FORMULA_LEVELMAGIC);
			return true;
		}

		case CALLBACK_PARAM_SKILLVALUE: {
			params.valueCallback = std::make_unique<ValueCallback>(COMBAT_FORMULA_SKILL);
			return true;
		}

		case CALLBACK_PARAM_TARGETTILE: {
			params.tileCallback = std::make_unique<TileCallback>();
			return true;
		}

		case CALLBACK_PARAM_TARGETCREATURE: {
			params.targetCallback = std::make_unique<TargetCallback>();
			return true;
		}

		case CALLBACK_PARAM_CHAINVALUE: {
			params.chainCallback = std::make_unique<ChainCallback>();
			params.chainCallback->setFromLua(true);
			return true;
		}

		case CALLBACK_PARAM_CHAINPICKER: {
			params.chainPickerCallback = std::make_unique<ChainPickerCallback>();
			return true;
		}
	}
	return false;
}

void Combat::setChainCallback(uint8_t chainTargets, uint8_t chainDistance, bool backtracking) {
	params.chainCallback = std::make_unique<ChainCallback>(chainTargets, chainDistance, backtracking);
	g_logger().trace("ChainCallback created: {}, with targets: {}, distance: {}, backtracking: {}", params.chainCallback != nullptr, chainTargets, chainDistance, backtracking);
}

CallBack* Combat::getCallback(CallBackParam_t key) const {
	switch (key) {
		case CALLBACK_PARAM_LEVELMAGICVALUE:
		case CALLBACK_PARAM_SKILLVALUE: {
			return params.valueCallback.get();
		}

		case CALLBACK_PARAM_TARGETTILE: {
			return params.tileCallback.get();
		}

		case CALLBACK_PARAM_TARGETCREATURE: {
			return params.targetCallback.get();
		}

		case CALLBACK_PARAM_CHAINVALUE: {
			return params.chainCallback.get();
		}

		case CALLBACK_PARAM_CHAINPICKER: {
			return params.chainPickerCallback.get();
		}
	}
	return nullptr;
}

bool Combat::applyMantraAbsorb(const std::shared_ptr<Player> &player, CombatType_t combatType, int32_t &value) {
	if (!player || value <= 0) {
		return false;
	}

	switch (combatType) {
		case COMBAT_FIREDAMAGE:
		case COMBAT_EARTHDAMAGE:
		case COMBAT_ENERGYDAMAGE:
		case COMBAT_ICEDAMAGE:
		case COMBAT_HOLYDAMAGE:
		case COMBAT_DEATHDAMAGE:
		case COMBAT_LIFEDRAIN:
		case COMBAT_MANADRAIN:
			break;
		default:
			return false;
	}

	const int32_t mantra = player->getEffectiveMantra();
	if (mantra <= 0) {
		return false;
	}

	value = std::max(0, value - mantra);
	return value == 0;
}

void Combat::harmonyHeal(const std::shared_ptr<Player> &casterPlayer, const std::shared_ptr<Player> &targetPlayer, const uint8_t charges) {
	if (!casterPlayer || !targetPlayer) {
		return;
	}
	CombatDamage damage;
	CombatParams combatParams;
	combatParams.origin = ORIGIN_HARMONY;

	// Each charge increases healing by 5%
	double multiplier = 1.0 + 0.05 * charges;

	// Get base healing value from caster
	uint16_t damageAndHealing = casterPlayer->calculateFlatDamageHealing();

	// Calculate min and max healing, apply multiplier
	auto damageAndHealingMin = static_cast<int32_t>(std::ceil(damageAndHealing * 2 * multiplier));
	damageAndHealingMin = std::max<int32_t>(10, damageAndHealingMin); // Enforce minimum

	auto damageAndHealingMax = static_cast<int32_t>(std::ceil(damageAndHealing * 2.3 * multiplier));
	damageAndHealingMax = std::max<int32_t>(25, damageAndHealingMax); // Enforce minimum

	// Setup non-aggressive healing parameters
	combatParams.aggressive = false;
	combatParams.impactEffect = CONST_ME_MAGIC_BLUE;

	// Set healing type and random healing amount
	damage.primary.type = COMBAT_HEALING;
	damage.primary.value = normal_random(damageAndHealingMin, damageAndHealingMax);

	// Apply healing to the target
	Combat::doCombatHealth(casterPlayer, targetPlayer, damage, combatParams);
}

void Combat::CombatHealthFunc(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params, CombatDamage* data) {
	if (!data) {
		g_logger().error("[{}]: CombatDamage is nullptr", __FUNCTION__);
		return;
	}
	assert(data);

	CombatDamage damage = *data;

	std::shared_ptr<Player> attackerPlayer = nullptr;
	if (caster) {
		attackerPlayer = caster->getPlayer();
	}

	std::shared_ptr<Monster> targetMonster = nullptr;
	if (target) {
		targetMonster = target->getMonster();
	}

	std::shared_ptr<Monster> attackerMonster = nullptr;
	if (caster) {
		attackerMonster = caster->getMonster();
	}

	std::shared_ptr<Player> targetPlayer = nullptr;
	if (target) {
		targetPlayer = target->getPlayer();
	}

	g_logger().trace("[{}] (old) eventcallback: 'creatureOnCombat', damage primary: '{}', secondary: '{}'", __FUNCTION__, damage.primary.value, damage.secondary.value);
	g_callbacks().executeCallback(EventCallback_t::creatureOnCombat, caster, target, std::ref(damage));
	g_logger().trace("[{}] (new) eventcallback: 'creatureOnCombat', damage primary: '{}', secondary: '{}'", __FUNCTION__, damage.primary.value, damage.secondary.value);

	if (attackerPlayer) {
		const auto &item = attackerPlayer->getWeapon();
		damage = applyImbuementElementalDamage(attackerPlayer, item, damage);
		g_events().eventPlayerOnCombat(attackerPlayer, target, item, damage);
		g_callbacks().executeCallback(EventCallback_t::playerOnCombat, attackerPlayer, target, item, std::ref(damage));

		if (targetPlayer && targetPlayer->getSkull() != SKULL_BLACK) {
			if (damage.primary.type != COMBAT_HEALING) {
				damage.primary.value /= 2;
			}
			if (damage.secondary.type != COMBAT_HEALING) {
				damage.secondary.value /= 2;
			}
		}

		const bool isAutoAttack = damage.origin == ORIGIN_MELEE || damage.origin == ORIGIN_RANGED || damage.origin == ORIGIN_FIST;
		if (isAutoAttack) {
			damage.damageMultiplier += attackerPlayer->getVirtuePartyBonusPercent(VOCATION_PALADIN_CIP);
		}

		const bool isSpellOrRuneDamage = damage.origin == ORIGIN_SPELL && (!damage.instantSpellName.empty() || !damage.runeSpellName.empty());
		if (damage.primary.type != COMBAT_HEALING && isSpellOrRuneDamage) {
			damage.damageMultiplier += attackerPlayer->getVirtuePartyBonusPercent(VOCATION_SORCERER_CIP);
		}

		if (damage.primary.type == COMBAT_HEALING) {
			damage.healingMultiplier += attackerPlayer->getVirtuePartyBonusPercent(VOCATION_DRUID_CIP);

			damage.primary.value *= attackerPlayer->getBuff(BUFF_HEALINGDEALT) / 100.;

			if (targetPlayer) {
				damage.primary.value *= targetPlayer->getBuff(BUFF_HEALINGRECEIVED) / 100.;
			}

			// Virtue of Sustain raises the healing of spells and runes, not potions: a potion reaches here as a heal the monk
			// casts on himself, with no spell name.
			const bool healingFromSpell = !damage.instantSpellName.empty() || !damage.runeSpellName.empty();
			if (healingFromSpell && params.origin != ORIGIN_HARMONY && attackerPlayer->getVirtue() == Virtue_t::Sustain && attackerPlayer->getPlayerVocationEnum() == VOCATION_MONK_CIP) {
				damage.primary.value *= attackerPlayer->hasCondition(CONDITION_SERENE) ? 1.70 : 1.35;
			}
		} else if (damage.origin == ORIGIN_FIST || damage.origin == ORIGIN_RANGED) {
			damage.primary.value *= attackerPlayer->getBuff(BUFF_AUTOATTACKDEALT) / 100.;
			damage.secondary.value *= attackerPlayer->getBuff(BUFF_AUTOATTACKDEALT) / 100.;
		}

		if (attackerPlayer->getPlayerVocationEnum() == VOCATION_MONK_CIP && damage.origin == ORIGIN_FIST) {
			auto bonusMantra = attackerPlayer->getMantra();
			auto bonusAscetic = attackerPlayer->wheel().getStage(WheelStage_t::ASCETIC);
			damage.primary.value -= bonusMantra * bonusAscetic;
			const auto monkMeeleBonus = attackerPlayer->kv()->get("monk-basic-atk-bonus");
			if (monkMeeleBonus.has_value()) {
				bool isSerene = attackerPlayer->hasCondition(CONDITION_SERENE);
				double bonusMultiplier = 1.0 + (isSerene ? 0.10 : 0.05) * monkMeeleBonus.value().getNumber();
				double newValue = static_cast<double>(damage.primary.value) * bonusMultiplier;
				damage.primary.value = static_cast<int32_t>(std::round(newValue));
			}
		}

		attackerPlayer->weaponProficiency().applySkillAutoAttackPercentage(damage);
		attackerPlayer->weaponProficiency().applySkillSpellPercentage(damage);
		attackerPlayer->weaponProficiency().applySkillSpellPercentage(damage, true);

		damage.damageMultiplier += attackerPlayer->wheel().getMajorStatConditional("Divine Empowerment", WheelMajor_t::DAMAGE);
		g_logger().trace("Wheel Divine Empowerment damage multiplier {}", damage.damageMultiplier);
	}

	if (damage.beamMasterySideDamagePercent != 0) {
		damage.primary.value = static_cast<int32_t>(std::round(static_cast<double>(damage.primary.value) * damage.beamMasterySideDamagePercent / 100.0));
		damage.secondary.value = static_cast<int32_t>(std::round(static_cast<double>(damage.secondary.value) * damage.beamMasterySideDamagePercent / 100.0));
	}

	if (g_game().combatBlockHit(damage, caster, target, params.blockedByShield, params.blockedByArmor, params.itemId != 0)) {
		return;
	}

	if (attackerPlayer && WeaponProficiencyCombat::hasOffensiveDamage(damage)) {
		applyWeaponProficiencyThresholdDamage(attackerPlayer, target, damage);
		attackerPlayer->weaponProficiency().applyOn(WeaponProficiencyHealth_t::LIFE, WeaponProficiencyGain_t::HIT);
		attackerPlayer->weaponProficiency().applyOn(WeaponProficiencyHealth_t::MANA, WeaponProficiencyGain_t::HIT);
	}

	// Player attacking monster
	if (attackerPlayer && targetMonster) {
		const auto &slot = attackerPlayer->getPreyWithMonster(targetMonster->getRaceId());
		if (slot && slot->isOccupied() && slot->bonus == PreyBonus_Damage && slot->bonusTimeLeft > 0) {
			damage.primary.value += static_cast<int32_t>(std::ceil((damage.primary.value * slot->bonusPercentage) / 100));
			damage.secondary.value += static_cast<int32_t>(std::ceil((damage.secondary.value * slot->bonusPercentage) / 100));
		}

		attackerPlayer->weaponProficiency().applyBestiaryDamage(damage, targetMonster);
		attackerPlayer->weaponProficiency().applyPowerfulFoeDamage(damage, targetMonster);

		// Monster type onPlayerAttack event
		targetMonster->onAttackedByPlayer(attackerPlayer);
	}

	// Monster attacking player
	if (attackerMonster && targetPlayer) {
		const auto &slot = targetPlayer->getPreyWithMonster(attackerMonster->getRaceId());
		if (slot && slot->isOccupied() && slot->bonus == PreyBonus_Defense && slot->bonusTimeLeft > 0) {
			damage.primary.value -= static_cast<int32_t>(std::ceil((damage.primary.value * slot->bonusPercentage) / 100));
			damage.secondary.value -= static_cast<int32_t>(std::ceil((damage.secondary.value * slot->bonusPercentage) / 100));
		}
	}

	if (g_game().combatChangeHealth(caster, target, damage)) {
		CombatConditionFunc(caster, target, params, &damage);
		CombatDispelFunc(caster, target, params, nullptr);

		if (damage.suppressCharms || !targetMonster || !attackerPlayer) {
			return;
		}

		// Auto-attacks (e.g. AoE ammunition) only trigger charms on the main target
		if ((damage.originalOrigin == ORIGIN_RANGED || damage.originalOrigin == ORIGIN_MELEE || damage.originalOrigin == ORIGIN_FIST)
		    && target != attackerPlayer->getAttackedCreature()) {
			return;
		}

		const uint16_t playerCharmRaceid = attackerPlayer->parseRacebyCharm(CHARM_FATAL);
		if (playerCharmRaceid == 0) {
			return;
		}

		const auto &mType = g_monsters().getMonsterType(targetMonster->getName());
		if (!mType || playerCharmRaceid != mType->info.raceid) {
			return;
		}

		const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_FATAL);
		if (!charm) {
			return;
		}

		if (charm->chance[attackerPlayer->getCharmTier(CHARM_FATAL)] < uniform_random(1, 10000) / 100.0) {
			return;
		}

		g_iobestiary().parseCharmCombat(charm, attackerPlayer, targetMonster);
	}
}

CombatDamage Combat::applyImbuementElementalDamage(const std::shared_ptr<Player> &attackerPlayer, std::shared_ptr<Item> item, CombatDamage damage) {
	if (!item) {
		return damage;
	}

	if (item->getWeaponType() == WEAPON_AMMO && attackerPlayer && attackerPlayer->getInventoryItem(CONST_SLOT_LEFT) != nullptr) {
		item = attackerPlayer->getInventoryItem(CONST_SLOT_LEFT);
	}

	for (uint8_t slotid = 0; slotid < item->getImbuementSlot(); slotid++) {
		ImbuementInfo imbuementInfo;
		if (!item->getImbuementInfo(slotid, &imbuementInfo)) {
			continue;
		}

		if (imbuementInfo.imbuement->combatType == COMBAT_NONE
		    || damage.primary.type == COMBAT_HEALING
		    || damage.secondary.type == COMBAT_HEALING) {
			continue;
		}

		if (damage.primary.type != COMBAT_PHYSICALDAMAGE) {
			break;
		}

		float damagePercent = imbuementInfo.imbuement->elementDamage / 100.0;

		damage.secondary.type = imbuementInfo.imbuement->combatType;
		damage.secondary.value = damage.primary.value * (damagePercent);
		damage.primary.value = damage.primary.value * (1 - damagePercent);

		if (imbuementInfo.imbuement->soundEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(item->getPosition(), imbuementInfo.imbuement->soundEffect, item->getHoldingPlayer());
		}

		// If damage imbuement is set, we can return without checking other slots
		break;
	}

	return damage;
}

void Combat::CombatManaFunc(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params, CombatDamage* data) {
	if (!data) {
		g_logger().error("[{}]: CombatDamage is nullptr", __FUNCTION__);
		return;
	}

	assert(data);
	CombatDamage damage = *data;
	if (damage.primary.value < 0) {
		if (caster && target && caster->getPlayer() && target->getSkull() != SKULL_BLACK && target->getPlayer()) {
			damage.primary.value /= 2;
		}
	}
	if (g_game().combatChangeMana(caster, target, damage)) {
		CombatConditionFunc(caster, target, params, nullptr);
		CombatDispelFunc(caster, target, params, nullptr);
	}
}

bool Combat::checkFearConditionAffected(const std::shared_ptr<Player> &player) {
	if (player->isImmuneFear()) {
		return false;
	}

	if (player->hasCondition(CONDITION_FEARED)) {
		return false;
	}

	const auto &party = player->getParty();
	if (party) {
		auto affectedCount = (party->getMemberCount() + 5) / 5;
		g_logger().debug("[{}] Player is member of a party, {} members can be feared", __FUNCTION__, affectedCount);

		for (const auto &member : party->getMembers()) {
			if (member->hasCondition(CONDITION_FEARED)) {
				affectedCount -= 1;
			}
		}

		if (affectedCount <= 0) {
			return false;
		}
	}

	return true;
}

void Combat::CombatConditionFunc(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params, CombatDamage* data) {
	if (params.origin == ORIGIN_MELEE && data && data->primary.value == 0 && data->secondary.value == 0) {
		return;
	}

	const auto &targetPlayer = target ? target->getPlayer() : nullptr;
	const auto &casterMonster = caster ? caster->getMonster() : nullptr;

	if (targetPlayer && casterMonster) {
		const auto &cleansableConditions = targetPlayer->getCleansableConditions();

		if (!cleansableConditions.empty()) {
			uint16_t playerCharmRaceid = targetPlayer->parseRacebyCharm(CHARM_CLEANSE);
			if (playerCharmRaceid != 0) {
				const auto &mType = casterMonster->getMonsterType();
				if (mType && playerCharmRaceid == mType->info.raceid) {
					const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_CLEANSE);
					const auto charmTier = targetPlayer->getCharmTier(CHARM_CLEANSE);
					// The summon of a player does not activate the charm.
					const auto &master = casterMonster->getMaster();
					const bool isPlayerSummon = master && master->getPlayer();
					if (charm && !isPlayerSummon && (charm->chance[charmTier] >= uniform_random(1, 10000) / 100.0)) {
						uint16_t conditionIndex = uniform_random(0, cleansableConditions.size() - 1);
						const auto &condition = cleansableConditions[conditionIndex];
						const auto conditionType = condition->getType();
						targetPlayer->cleanseCondition(conditionType);
						if (!charm->cancelMessage.empty()) {
							targetPlayer->onCleanseCondition(conditionType);
						}

						return;
					}
				}
			}
		}
	}

	for (const auto &condition : params.conditionList) {
		ConditionType_t appliedConditionType = condition->getType();
		const bool convertedDamageCondition = data
			&& data->elementalSpellCast.converted
			&& condition->dynamic_self_cast<ConditionDamage>() != nullptr;
		if (convertedDamageCondition) {
			const auto convertedType = DamageToConditionType(data->elementalSpellCast.resolvedType);
			if (convertedType != CONDITION_NONE) {
				appliedConditionType = convertedType;
			}
		}

		if (targetPlayer) {
			if (appliedConditionType != CONDITION_FEARED && targetPlayer->isImmuneCleanse(appliedConditionType)) {
				return;
			}

			if (appliedConditionType == CONDITION_FEARED && !checkFearConditionAffected(targetPlayer)) {
				return;
			}
		}

		if (caster == target || (target && !target->isImmune(appliedConditionType))) {
			auto conditionCopy = condition->clone();
			conditionCopy->setType(appliedConditionType);
			if (const auto &conditionDamage = conditionCopy->dynamic_self_cast<ConditionDamage>()) {
				conditionDamage->setSourceSpellType(params.sourceSpellType);
			}
			const bool isShieldAttackDebuff = conditionCopy->getType() == CONDITION_ATTRIBUTES
				&& conditionCopy->getSubId() == static_cast<uint32_t>(AttrSubId_t::ShieldAttackDebuff);
			if (data && isShieldAttackDebuff) {
				if (const auto &conditionAttributes = conditionCopy->dynamic_self_cast<ConditionAttributes>()) {
					conditionAttributes->setShieldAttackDamageReductionBonus(data->damageReductionMultiplier);
				}
			}
			if (caster) {
				conditionCopy->setParam(CONDITION_PARAM_OWNER, caster->getID());
				conditionCopy->setPositionParam(CONDITION_PARAM_CASTER_POSITION, caster->getPosition());
			}

			// TODO: infight condition until all aggressive conditions has ended
			if (target) {
				target->addCombatCondition(conditionCopy, caster && caster->getPlayer() != nullptr);
			}
		}
	}
}

void Combat::CombatDispelFunc(const std::shared_ptr<Creature> &, const std::shared_ptr<Creature> &target, const CombatParams &params, CombatDamage*) {
	if (target) {
		target->removeCombatCondition(params.dispelType);
	}
}

void Combat::CombatNullFunc(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params, CombatDamage*) {
	CombatConditionFunc(caster, target, params, nullptr);
	CombatDispelFunc(caster, target, params, nullptr);
}

uint16_t Combat::monkEffectByElementalBond(CombatType_t combatType, uint16_t effect) {
	switch (effect) {
		case CONST_ME_WHIRLWIND_BLOW_WHITE:
		case CONST_ME_PULSE_WHITE:
		case CONST_ME_CLAW_WHITE:
		case CONST_ME_OUTBURST_WHITE:
			switch (combatType) {
				case COMBAT_NONE:
				case COMBAT_PHYSICALDAMAGE:
					return effect; // WHITE
				case COMBAT_EARTHDAMAGE:
					return effect + 1; // GREEN
				case COMBAT_FIREDAMAGE:
					return effect + 2; // PINK
				default:
					return effect; // fallback: WHITE
			}
		case CONST_ME_BLOW_WHITE:
			switch (combatType) {
				case COMBAT_NONE:
				case COMBAT_PHYSICALDAMAGE:
					return effect; // WHITE
				case COMBAT_EARTHDAMAGE:
					return effect + 1; // GREEN
				case COMBAT_ICEDAMAGE:
					return effect + 2; // BLUE
				case COMBAT_FIREDAMAGE:
					return effect + 3; // PINK
				default:
					return effect; // fallback: WHITE
			}
		case CONST_ME_WHITE_ENERGY_SPARK:
			return effect; // Don't have variants
		default:
			return effect;
	}
}

void Combat::sendCombatEffect(const std::shared_ptr<Creature> &caster, const Position &position, uint16_t effect) {
	const auto &casterPlayer = caster ? caster->getPlayer() : nullptr;

	// If not a Monk player, use the original effect
	if (!casterPlayer || casterPlayer->getPlayerVocationEnum() != VOCATION_MONK_CIP) {
		g_game().addMagicEffect(position, effect, caster);
		return;
	}

	// If Monk has an elemental weapon, adjust the effect
	if (const auto &weapon = casterPlayer->getWeapon(true)) {
		const auto &it = Item::items[weapon->getID()];
		effect = monkEffectByElementalBond(it.elementalBond, effect);
	}

	g_game().addMagicEffect(position, effect, caster);
}

void Combat::combatTileEffects(const CreatureVector &spectators, const std::shared_ptr<Creature> &caster, const std::shared_ptr<Tile> &tile, const CombatParams &params) {
	if (params.itemId != 0) {
		uint16_t itemId = params.itemId;
		switch (itemId) {
			case ITEM_FIREFIELD_PERSISTENT_FULL:
				itemId = ITEM_FIREFIELD_PVP_FULL;
				break;

			case ITEM_FIREFIELD_PERSISTENT_MEDIUM:
				itemId = ITEM_FIREFIELD_PVP_MEDIUM;
				break;

			case ITEM_FIREFIELD_PERSISTENT_SMALL:
				itemId = ITEM_FIREFIELD_PVP_SMALL;
				break;

			case ITEM_ENERGYFIELD_PERSISTENT:
				itemId = ITEM_ENERGYFIELD_PVP;
				break;

			case ITEM_POISONFIELD_PERSISTENT:
				itemId = ITEM_POISONFIELD_PVP;
				break;

			case ITEM_MAGICWALL_PERSISTENT:
				itemId = ITEM_MAGICWALL;
				break;

			case ITEM_WILDGROWTH_PERSISTENT:
				itemId = ITEM_WILDGROWTH;
				break;

			default:
				break;
		}

		bool attachExpertFieldContext = false;
		if (caster) {
			std::shared_ptr<Player> casterPlayer;
			if (caster->isSummon()) {
				casterPlayer = caster->getMaster()->getPlayer();
			} else {
				casterPlayer = caster->getPlayer();
			}

			if (casterPlayer) {
				const bool noPvpField = g_game().getWorldType() == WORLD_TYPE_NO_PVP || tile->hasFlag(TILESTATE_NOPVPZONE);
				if (noPvpField) {
					if (itemId == ITEM_FIREFIELD_PVP_FULL) {
						itemId = ITEM_FIREFIELD_NOPVP;
					} else if (itemId == ITEM_POISONFIELD_PVP) {
						itemId = ITEM_POISONFIELD_NOPVP;
					} else if (itemId == ITEM_ENERGYFIELD_PVP) {
						itemId = ITEM_ENERGYFIELD_NOPVP;
					} else if (itemId == ITEM_MAGICWALL) {
						itemId = ITEM_MAGICWALL_SAFE;
					} else if (itemId == ITEM_WILDGROWTH) {
						itemId = ITEM_WILDGROWTH_SAFE;
					}
				} else {
					const bool expertPvpWall = ExpertPvp::isEnabled() && (itemId == ITEM_MAGICWALL || itemId == ITEM_WILDGROWTH);
					attachExpertFieldContext = ExpertPvp::isEnabled() && ExpertPvp::isExpertFieldItem(itemId);
					if (expertPvpWall) {
						itemId = itemId == ITEM_MAGICWALL ? ITEM_MAGICWALL_SAFE : ITEM_WILDGROWTH_SAFE;
					}

					const bool pvpDamagingField = itemId == ITEM_FIREFIELD_PVP_FULL || itemId == ITEM_POISONFIELD_PVP || itemId == ITEM_ENERGYFIELD_PVP;
					const bool legacyBlockingWall = !expertPvpWall && (itemId == ITEM_MAGICWALL || itemId == ITEM_WILDGROWTH);
					if (pvpDamagingField || legacyBlockingWall) {
						casterPlayer->addInFightTicks();
					}
				}
			}
		}

		const auto &item = Item::CreateItem(itemId);
		if (caster) {
			item->setOwner(caster);
			if (attachExpertFieldContext) {
				[[maybe_unused]] const auto fieldContext = ExpertPvp::attachFieldContext(item, caster);
			}
		}
		if (const auto &magicField = item->getMagicField()) {
			magicField->setSourceSpellType(params.sourceSpellType);
		}

		ReturnValue ret = g_game().internalAddItem(tile, item);
		if (ret == RETURNVALUE_NOERROR) {
			item->startDecaying();
		}
	}

	if (params.tileCallback) {
		params.tileCallback->onTileCombat(caster, tile);
	}

	if (params.impactEffect != CONST_ME_NONE) {
		Combat::sendCombatEffect(caster, tile->getPosition(), params.impactEffect);
	}

	if (params.soundImpactEffect != SoundEffect_t::SILENCE) {
		g_game().sendDoubleSoundEffect(tile->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
	} else if (params.soundCastEffect != SoundEffect_t::SILENCE) {
		g_game().sendSingleSoundEffect(tile->getPosition(), params.soundCastEffect, caster);
	}
}

void Combat::postCombatEffects(const std::shared_ptr<Creature> &caster, const Position &origin, const Position &pos, const CombatParams &params) {
	if (caster && params.distanceEffect != CONST_ANI_NONE) {
		addDistanceEffect(caster, origin, pos, params.distanceEffect);
	}

	if (params.soundImpactEffect != SoundEffect_t::SILENCE) {
		g_game().sendDoubleSoundEffect(pos, params.soundCastEffect, params.soundImpactEffect, caster);
	} else if (params.soundCastEffect != SoundEffect_t::SILENCE) {
		g_game().sendSingleSoundEffect(pos, params.soundCastEffect, caster);
	}
}

void Combat::addDistanceEffect(const std::shared_ptr<Creature> &caster, const Position &fromPos, const Position &toPos, uint16_t effect) {
	if (effect == CONST_ANI_WEAPONTYPE) {
		if (!caster) {
			return;
		}

		const auto &player = caster->getPlayer();
		if (!player) {
			return;
		}

		switch (player->getWeaponType()) {
			case WEAPON_FIST:
				effect = CONST_ANI_CAKE;
				break;
			case WEAPON_AXE:
				effect = CONST_ANI_WHIRLWINDAXE;
				break;
			case WEAPON_SWORD:
				effect = CONST_ANI_WHIRLWINDSWORD;
				break;
			case WEAPON_CLUB:
				effect = CONST_ANI_WHIRLWINDCLUB;
				break;
			case WEAPON_MISSILE: {
				auto weapon = player->getWeapon();
				if (weapon) {
					const auto &iType = Item::items[weapon->getID()];
					effect = iType.shootType;
				}
				break;
			}
			default:
				effect = CONST_ANI_NONE;
				break;
		}
	}

	if (effect != CONST_ANI_NONE) {
		g_game().addDistanceEffect(fromPos, toPos, effect, caster);
	}
}

void Combat::doChainEffect(const std::shared_ptr<Creature> &caster, const Position &origin, const Position &dest, uint16_t effect) {
	if (effect > 0) {
		std::vector<Direction> dirList;

		FindPathParams fpp;
		fpp.minTargetDist = 0;
		fpp.maxTargetDist = 1;
		fpp.maxSearchDist = 9;
		Position pos = origin;
		if (g_game().map.getPathMatching(origin, dirList, FrozenPathingConditionCall(dest), fpp)) {
			for (const auto &dir : dirList) {
				pos = getNextPosition(dir, pos);
				Combat::sendCombatEffect(caster, pos, effect);
			}
		}
		Combat::sendCombatEffect(caster, dest, effect);
	}
}

void Combat::setupChain(const std::shared_ptr<Weapon> &weapon) {
	if (!weapon) {
		return;
	}

	if (weapon->isChainDisabled()) {
		return;
	}

	const auto &weaponType = weapon->getWeaponType();
	if (weaponType == WEAPON_NONE || weaponType == WEAPON_SHIELD || weaponType == WEAPON_AMMO || weaponType == WEAPON_DISTANCE || weaponType == WEAPON_MISSILE) {
		return;
	}

	// clang-format off
	static std::list<uint32_t> areaList = {
		0, 0, 0, 1, 0, 0, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 0,
		1, 1, 1, 3, 1, 1, 1,
		0, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 0, 0, 1, 0, 0, 0,
	};
	// clang-format on
	auto area = std::make_unique<AreaCombat>();
	area->setupArea(areaList, 7);
	setArea(area);
	g_logger().trace("Weapon: {}, element type: {}", Item::items[weapon->getID()].name, weapon->params.combatType);
	setParam(COMBAT_PARAM_TYPE, weapon->params.combatType);
	if (weaponType != WEAPON_WAND) {
		setParam(COMBAT_PARAM_BLOCKARMOR, true);
	}

	weapon->params.chainCallback = std::make_unique<ChainCallback>();

	auto setCommonValues = [this, weapon](double formula, SoundEffect_t impactSound, uint32_t effect) {
		double weaponSkillFormula = weapon->getChainSkillValue();
		setPlayerCombatValues(COMBAT_FORMULA_SKILL, 0, 0, weaponSkillFormula ? weaponSkillFormula : formula, 0);
		setParam(COMBAT_PARAM_IMPACTSOUND, impactSound);
		setParam(COMBAT_PARAM_EFFECT, effect);
		setParam(COMBAT_PARAM_BLOCKARMOR, true);
	};

	setChainCallback(g_configManager().getNumber(COMBAT_CHAIN_TARGETS), 1, true);

	switch (weaponType) {
		case WEAPON_FIST:
			setCommonValues(g_configManager().getFloat(COMBAT_CHAIN_SKILL_FORMULA_FIST), HUMAN_CLOSE_ATK_FIST, CONST_ME_SLASH);
			break;
		case WEAPON_SWORD:
			setCommonValues(g_configManager().getFloat(COMBAT_CHAIN_SKILL_FORMULA_SWORD), MELEE_ATK_SWORD, CONST_ME_SLASH);
			break;
		case WEAPON_CLUB:
			setCommonValues(g_configManager().getFloat(COMBAT_CHAIN_SKILL_FORMULA_CLUB), MELEE_ATK_CLUB, CONST_ME_BLACK_BLOOD);
			break;
		case WEAPON_AXE:
			setCommonValues(g_configManager().getFloat(COMBAT_CHAIN_SKILL_FORMULA_AXE), MELEE_ATK_AXE, CONST_ANI_WHIRLWINDAXE);
			break;
	}

	if (weaponType == WEAPON_WAND) {
		static const std::map<CombatType_t, std::pair<MagicEffectClasses, MagicEffectClasses>> elementEffects = {
			{ COMBAT_DEATHDAMAGE, { CONST_ME_MORTAREA, CONST_ME_BLACK_BLOOD } },
			{ COMBAT_ENERGYDAMAGE, { CONST_ME_ENERGYAREA, CONST_ME_PINK_ENERGY_SPARK } },
			{ COMBAT_FIREDAMAGE, { CONST_ME_FIREATTACK, CONST_ME_FIREATTACK } },
			{ COMBAT_ICEDAMAGE, { CONST_ME_ICEATTACK, CONST_ME_ICEATTACK } },
			{ COMBAT_EARTHDAMAGE, { CONST_ME_STONES, CONST_ME_POISONAREA } },
		};

		auto it = elementEffects.find(weapon->getElementType());
		if (it != elementEffects.end()) {
			setPlayerCombatValues(COMBAT_FORMULA_SKILL, 0, 0, 1.0, 0);
			setParam(COMBAT_PARAM_EFFECT, it->second.first);
			setParam(COMBAT_PARAM_CHAIN_EFFECT, it->second.second);
		}
	}
}

bool Combat::doCombatChain(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, bool aggressive, ElementalSpellCastSnapshot elementalSpellCast) const {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!params.chainCallback || !caster) {
		return false;
	}

	uint8_t maxTargets = 0;
	uint8_t chainDistance = 0;
	uint8_t initialRange = 0;
	uint8_t damageReduction = 0;
	bool backtracking = false;
	bool fanOut = false;
	if (!params.chainCallback->getChainValues(caster, maxTargets, chainDistance, backtracking, fanOut, initialRange, damageReduction)) {
		return false;
	}
	auto targets = fanOut
		? pickForkTargets(caster, params, chainDistance, maxTargets, initialRange, aggressive, target)
		: pickChainTargets(caster, params, chainDistance, maxTargets, initialRange, aggressive, backtracking, target);

	g_logger().debug("[{}] Chain targets: {}", __FUNCTION__, targets.size());
	if (targets.empty() || (targets.size() == 1 && targets.begin()->second.empty())) {
		return false;
	}

	int affected = 0;
	for (const auto &entry : targets) {
		affected += static_cast<int>(entry.second.size());
	}
	uint64_t chainIndex = 0;
	const uint64_t chainDelay = std::max<int32_t>(50, g_configManager().getNumber(COMBAT_CHAIN_DELAY));
	const auto weakCombat = weak_from_this();
	if (weakCombat.expired()) {
		g_logger().error("[{}] Chain combat requires shared ownership", __FUNCTION__);
		return false;
	}
	const std::weak_ptr<Creature> weakCaster = caster;
	for (const auto &[from, toVector] : targets) {
		const auto delay = static_cast<uint32_t>(std::min<uint64_t>(chainIndex * chainDelay, std::numeric_limits<uint32_t>::max()));
		const double damageMultiplier = std::max(0.0, 1.0 - (static_cast<double>(damageReduction) / 100.0 * chainIndex));
		++chainIndex;
		for (const auto &to : toVector) {
			const auto &nextTarget = g_game().getCreatureByID(to);
			if (!nextTarget) {
				continue;
			}
			const std::weak_ptr<Creature> weakTarget = nextTarget;
			g_dispatcher().scheduleEvent(
				delay, [weakCombat, weakCaster, weakTarget, from, affected, damageMultiplier, elementalSpellCast]() {
					const auto combat = weakCombat.lock();
					const auto caster = weakCaster.lock();
					const auto nextTarget = weakTarget.lock();
					if (combat && caster && nextTarget && !caster->isRemoved() && !caster->isDead() && !nextTarget->isRemoved() && !nextTarget->isDead()) {
						Combat::doChainEffect(caster, from, nextTarget->getPosition(), combat->params.chainEffect);
						combat->doCombat(caster, nextTarget, from, affected, damageMultiplier, elementalSpellCast);
					}
				},
				"Combat::doCombatChain"
			);
		}
	}

	return true;
}

bool Combat::doCombat(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, ElementalSpellCastSnapshot elementalSpellCast, uint32_t instantSpellCastToken) const {
	bool result;
	if (caster != nullptr && params.chainCallback) {
		result = doCombatChain(caster, target, params.aggressive, elementalSpellCast);
	} else {
		result = doCombat(caster, target, caster != nullptr ? caster->getPosition() : Position(), 1, 1.0, elementalSpellCast);
	}

	if (result) {
		tryHomingMissile(caster, instantSpellCastToken);
	}
	return result;
}

bool Combat::doCombat(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const Position &origin, int affected /* = 1 */, double damageMultiplier /* = 1.0 */, ElementalSpellCastSnapshot elementalSpellCast) const {
	// target combat callback function
	if (params.combatType != COMBAT_NONE) {
		CombatDamage damage = getCombatDamage(caster, target, elementalSpellCast);
		damage.primary.value = static_cast<int32_t>(std::round(damage.primary.value * damageMultiplier));
		damage.secondary.value = static_cast<int32_t>(std::round(damage.secondary.value * damageMultiplier));
		damage.affected = affected;
		if (damage.primary.type != COMBAT_MANADRAIN) {
			doCombatHealth(caster, target, origin, damage, params);
		} else {
			doCombatMana(caster, target, origin, damage, params);
		}
	} else {
		doCombatDefault(caster, target, origin, params);
	}

	return true;
}

bool Combat::doCombat(const std::shared_ptr<Creature> &caster, const Position &position, ElementalSpellCastSnapshot elementalSpellCast, uint32_t instantSpellCastToken) const {
	bool result = true;
	if (caster != nullptr && params.chainCallback) {
		result = doCombatChain(caster, caster, params.aggressive, elementalSpellCast);
	} else {
		// area combat callback function
		if (params.combatType != COMBAT_NONE) {
			CombatDamage damage = getCombatDamage(caster, nullptr, elementalSpellCast);
			if (damage.primary.type != COMBAT_MANADRAIN) {
				doCombatHealth(caster, position, area, damage, params);
			} else {
				doCombatMana(caster, position, area, damage, params);
			}
		} else {
			auto origin = caster != nullptr ? caster->getPosition() : Position();
			CombatFunc(caster, origin, position, area, params, CombatNullFunc, nullptr);
		}
	}

	if (result) {
		tryHomingMissile(caster, instantSpellCastToken);
	}
	return result;
}

void Combat::tryHomingMissile(const std::shared_ptr<Creature> &caster, uint32_t instantSpellCastToken) const {
	if (!caster || caster->isRemoved()
	    || !WeaponProficiencyHoming::isEligibleSpell(params.aggressive, params.combatType, !instantSpellName.empty(), !runeSpellName.empty())) {
		return;
	}

	const auto &player = caster->getPlayer();
	if (!player) {
		return;
	}

	const auto &homingMissile = player->weaponProficiency().getHomingMissile();
	if (!homingMissile.isActive()) {
		return;
	}

	const auto originalTargetId = player->consumeHomingMissileRoll(instantSpellCastToken);
	if (!originalTargetId
	    || !WeaponProficiencyHoming::shouldTrigger(
			homingMissile.probability,
			uniform_random(1, WeaponProficiencyHoming::ROLL_SCALE)
		)) {
		return;
	}

	std::vector<std::shared_ptr<Creature>> targets;
	for (const auto &candidate : Spectators().find<Creature>(
			 player->getPosition(), false,
			 homingMissile.range, homingMissile.range,
			 homingMissile.range, homingMissile.range
		 )) {
		if (!candidate || candidate == caster || candidate->isRemoved() || candidate->getHealth() <= 0
		    || !WeaponProficiencyHoming::isAlternativeTarget(candidate->getID(), *originalTargetId)
		    || Combat::canTargetCreature(player, candidate) != RETURNVALUE_NOERROR
		    || !g_game().isSightClear(player->getPosition(), candidate->getPosition(), true)) {
			continue;
		}

		targets.emplace_back(candidate);
	}

	if (targets.empty()) {
		return;
	}

	const int32_t damageValue = WeaponProficiencyHoming::calculateDamage(player->getLevel(), homingMissile.multiplier);
	if (damageValue == 0) {
		return;
	}

	const auto &target = targets[static_cast<size_t>(uniform_random(0, static_cast<int32_t>(targets.size() - 1)))];
	CombatDamage damage;
	damage.primary.type = homingMissile.element;
	damage.primary.value = damageValue;
	damage.origin = ORIGIN_SPELL;
	damage.extension = true;
	damage.exString = "(Homing Missile)";

	CombatParams homingParams;
	homingParams.combatType = homingMissile.element;
	homingParams.origin = ORIGIN_SPELL;
	homingParams.aggressive = true;

	Combat::addDistanceEffect(player, player->getPosition(), target->getPosition(), homingMissile.missileId);
	Combat::doCombatHealth(player, target, damage, homingParams);
}

void Combat::CombatBeamMasteryFunc(const std::shared_ptr<Creature> &caster, const Position &origin, const Position &toPos, const std::unique_ptr<AreaCombat> &area, const CombatParams &params, const CombatFunction &func, CombatDamage* data, uint8_t sideDamagePercent) {
	std::vector<std::shared_ptr<Tile>> centralTileList;
	std::vector<std::shared_ptr<Tile>> sideTileList;
	getCombatArea(caster->getPosition(), toPos, area, centralTileList);
	area->getBeamMasteryList(caster->getPosition(), toPos, sideTileList, getDirectionTo(toPos, caster->getPosition()));

	const auto &casterPlayer = caster->getPlayer();
	uint32_t maxX = 0;
	uint32_t maxY = 0;
	std::vector<std::shared_ptr<Creature>> centralTargets;
	std::vector<std::shared_ptr<Creature>> sideTargets;

	const auto collectTargets = [&](const std::vector<std::shared_ptr<Tile>> &tileList, std::vector<std::shared_ptr<Creature>> &targets) {
		for (const auto &tile : tileList) {
			if (g_game().getWorldType() == WORLD_TYPE_NO_PVP && tile->getPosition() == origin && !casterPlayer->isFirstOnStack()) {
				casterPlayer->sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
				casterPlayer->sendMagicEffect(origin, CONST_ME_POFF);
				return false;
			}

			const Position &tilePos = tile->getPosition();
			maxX = std::max<uint32_t>(maxX, Position::getDistanceX(tilePos, toPos));
			maxY = std::max<uint32_t>(maxY, Position::getDistanceY(tilePos, toPos));

			if (canDoCombat(caster, tile, params.aggressive, params.ignoreCasterFloor) != RETURNVALUE_NOERROR) {
				continue;
			}

			if (CreatureVector* creatures = tile->getCreatures()) {
				const auto &topCreature = tile->getTopCreature();
				CreatureVector creaturesCopy = *creatures;
				for (const auto &creature : creaturesCopy) {
					if (params.targetCasterOrTopMost) {
						if (caster->getTile() == tile) {
							if (creature != caster) {
								continue;
							}
						} else if (creature != topCreature) {
							continue;
						}
					}

					if (!params.aggressive || (caster != creature && canDoCombatWithExpertPvp(caster, creature, params.aggressive, ExpertPvpActionKind::AreaSpell))) {
						targets.emplace_back(creature);
					}
				}
			}
		}
		return true;
	};

	if (!collectTargets(centralTileList, centralTargets) || !collectTargets(sideTileList, sideTargets)) {
		return;
	}

	std::vector<std::shared_ptr<Creature>> affectedTargets;
	affectedTargets.reserve(centralTargets.size() + sideTargets.size());
	affectedTargets.insert(affectedTargets.end(), centralTargets.begin(), centralTargets.end());
	affectedTargets.insert(affectedTargets.end(), sideTargets.begin(), sideTargets.end());

	CombatDamage tmpDamage = *data;
	tmpDamage.affected = static_cast<int>(affectedTargets.size());
	const int32_t baseDamageMultiplier = tmpDamage.damageMultiplier;
	casterPlayer->wheel().applyBeamMasteryBonus(tmpDamage, centralTargets.size());
	const int32_t centralDamageMultiplierDelta = tmpDamage.damageMultiplier - baseDamageMultiplier;

	// Resolve critical and fatal extensions once for the complete beam.
	auto extensionsDamage = tmpDamage;
	applyExtensions(caster, affectedTargets, extensionsDamage, params);
	if (affectedTargets.size() == 1) {
		tmpDamage = extensionsDamage;
	}

	std::unordered_map<Creature*, CombatDamage> resolvedDamages;
	resolvedDamages.reserve(affectedTargets.size());
	for (const auto &target : affectedTargets) {
		CombatDamage targetDamage = target->getCombatDamage();
		if (targetDamage.isEmpty()) {
			targetDamage = tmpDamage;
		}
		resolvedDamages.emplace(target.get(), std::move(targetDamage));
		target->setCombatDamage(CombatDamage());
	}

	const int32_t rangeX = maxX + MAP_MAX_VIEW_PORT_X;
	const int32_t rangeY = maxY + MAP_MAX_VIEW_PORT_Y;
	auto spectators = Spectators().find<Player>(toPos, true, rangeX, rangeX, rangeY, rangeY);
	std::unordered_set<Creature*> processedTargets;
	processedTargets.reserve(affectedTargets.size());
	std::unordered_set<Creature*> sideTargetSet;
	sideTargetSet.reserve(sideTargets.size());
	for (const auto &sideTarget : sideTargets) {
		sideTargetSet.emplace(sideTarget.get());
	}

	const auto executeTiles = [&](const std::vector<std::shared_ptr<Tile>> &tileList) {
		for (const auto &tile : tileList) {
			if (canDoCombat(caster, tile, params.aggressive, params.ignoreCasterFloor) != RETURNVALUE_NOERROR) {
				continue;
			}

			if (CreatureVector* creatures = tile->getCreatures()) {
				const auto &topCreature = tile->getTopCreature();
				CreatureVector creaturesCopy = *creatures;
				for (const auto &creature : creaturesCopy) {
					if (params.targetCasterOrTopMost) {
						if (caster->getTile() == tile) {
							if (creature != caster) {
								continue;
							}
						} else if (creature != topCreature) {
							continue;
						}
					}

					if (!params.aggressive || (caster != creature && canDoCombatWithExpertPvp(caster, creature, params.aggressive, ExpertPvpActionKind::AreaSpell))) {
						const auto damageIt = resolvedDamages.find(creature.get());
						if (damageIt == resolvedDamages.end() || !processedTargets.emplace(creature.get()).second) {
							continue;
						}

						if (params.aggressive) {
							applyExpertPvpCombatSideEffects(ExpertPvpActionKind::AreaSpell, caster, creature);
						}
						if (func) {
							CombatDamage creatureDamage = damageIt->second;

							if (sideTargetSet.contains(creature.get())) {
								// The legacy damage bonus applies only to targets in the central beam.
								creatureDamage.damageMultiplier -= centralDamageMultiplierDelta;
								creatureDamage.beamMasterySideDamagePercent = sideDamagePercent;
							}

							func(caster, creature, params, &creatureDamage);
						}
						if (params.targetCallback) {
							params.targetCallback->onTargetCombat(caster, creature);
						}

						if (params.targetCasterOrTopMost) {
							break;
						}
					}
				}
			}
			combatTileEffects(spectators.data(), caster, tile, params);
		}
	};

	executeTiles(centralTileList);
	executeTiles(sideTileList);
	postCombatEffects(caster, origin, toPos, params);
}

void Combat::CombatFunc(const std::shared_ptr<Creature> &caster, const Position &origin, const Position &toPos, const std::unique_ptr<AreaCombat> &area, const CombatParams &params, const CombatFunction &func, CombatDamage* data) {
	std::vector<std::shared_ptr<Tile>> tileList;

	const std::shared_ptr<Player> &casterPlayer = caster ? caster->getPlayer() : nullptr;
	if (casterPlayer && data && area) {
		const uint8_t sideDamagePercent = casterPlayer->wheel().getBeamMasterySideDamage(data->instantSpellName);
		if (sideDamagePercent != 0) {
			CombatBeamMasteryFunc(caster, origin, toPos, area, params, func, data, sideDamagePercent);
			return;
		}
	}

	if (caster) {
		getCombatArea(caster->getPosition(), toPos, area, tileList);
	} else {
		getCombatArea(toPos, toPos, area, tileList);
	}

	uint32_t maxX = 0;
	uint32_t maxY = 0;
	const bool expertArea = params.aggressive && casterPlayer && ExpertPvp::isEnabled();
	std::vector<std::shared_ptr<Creature>> affectedTargets;

	// Calculate the max viewable range and affected creatures
	for (const auto &tile : tileList) {
		// If the caster is a player and the world is no pvp, we need to check if there are more than one player in the tile and skip the combat
		if (casterPlayer && g_game().getWorldType() == WORLD_TYPE_NO_PVP && tile->getPosition() == origin) {
			if (!casterPlayer->isFirstOnStack()) {
				casterPlayer->sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
				casterPlayer->sendMagicEffect(origin, CONST_ME_POFF);
				return;
			}
		}

		const Position &tilePos = tile->getPosition();

		uint32_t diff = Position::getDistanceX(tilePos, toPos);
		if (diff > maxX) {
			maxX = diff;
		}
		diff = Position::getDistanceY(tilePos, toPos);
		if (diff > maxY) {
			maxY = diff;
		}

		if (canDoCombat(caster, tile, params.aggressive, params.ignoreCasterFloor) != RETURNVALUE_NOERROR) {
			continue;
		}

		if (CreatureVector* creatures = tile->getCreatures()) {
			const auto &topCreature = tile->getTopCreature();
			CreatureVector creaturesCopy = *creatures;
			for (const auto &creature : creaturesCopy) {
				if (expertArea && params.itemId != 0 && isPlayerCombat(creature)) {
					continue; // Field contact handles aggression, never the casting pass.
				}
				if (params.targetCasterOrTopMost) {
					if (caster && caster->getTile() == tile) {
						if (creature != caster) {
							continue;
						}
					} else if (creature != topCreature) {
						continue;
					}
				}

				if (!params.aggressive || (caster != creature && canDoCombatWithExpertPvp(caster, creature, params.aggressive, ExpertPvpActionKind::AreaSpell))) {
					affectedTargets.push_back(creature);
				}
			}
		}
	}

	const int32_t rangeX = maxX + MAP_MAX_VIEW_PORT_X;
	const int32_t rangeY = maxY + MAP_MAX_VIEW_PORT_Y;

	CombatDamage tmpDamage;
	if (data) {
		tmpDamage = *data;
	}

	auto spectators = Spectators().find<Player>(toPos, true, rangeX, rangeX, rangeY, rangeY);

	tmpDamage.affected = affectedTargets.size();
	if (casterPlayer) {
		casterPlayer->wheel().applyBeamMasteryBonus(tmpDamage, affectedTargets.size());
	}

	// The apply extensions can't modifify the damage value, so we need to create a copy of the damage value
	auto extensionsDamage = tmpDamage;
	applyExtensions(caster, affectedTargets, extensionsDamage, params);
	if (affectedTargets.size() == 1) {
		tmpDamage = extensionsDamage;
	}
	for (const auto &tile : tileList) {
		if (canDoCombat(caster, tile, params.aggressive, params.ignoreCasterFloor) != RETURNVALUE_NOERROR) {
			continue;
		}

		if (CreatureVector* creatures = tile->getCreatures()) {
			const auto &topCreature = tile->getTopCreature();
			// A copy of the tile's creature list is made because modifications to this vector, such as adding or removing creatures through a Lua callback, may occur during the iteration within the for loop.
			CreatureVector creaturesCopy = *creatures;
			for (const auto &creature : creaturesCopy) {
				if (params.targetCasterOrTopMost) {
					if (caster && caster->getTile() == tile) {
						if (creature != caster) {
							continue;
						}
					} else if (creature != topCreature) {
						continue;
					}
				}

				if (!params.aggressive || (caster != creature && canDoCombatWithExpertPvp(caster, creature, params.aggressive, ExpertPvpActionKind::AreaSpell))) {
					if (expertArea && isPlayerCombat(creature) && std::ranges::find(affectedTargets, creature) == affectedTargets.end()) {
						continue;
					}
					if (params.aggressive) {
						applyExpertPvpCombatSideEffects(ExpertPvpActionKind::AreaSpell, caster, creature);
					}
					if (func) {
						auto creatureDamage = creature->getCombatDamage();
						if (!creatureDamage.isEmpty()) {
							func(caster, creature, params, &creatureDamage);
							// Reset the creature's combat damage
							creature->setCombatDamage(CombatDamage());
						} else {
							func(caster, creature, params, &tmpDamage);
						}
					}
					if (params.targetCallback) {
						params.targetCallback->onTargetCombat(caster, creature);
					}

					if (params.targetCasterOrTopMost) {
						break;
					}
				}
			}
		}
		combatTileEffects(spectators.data(), caster, tile, params);
	}

	postCombatEffects(caster, origin, toPos, params);
}

void Combat::doCombatHealth(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, CombatDamage &damage, const CombatParams &params) {
	doCombatHealth(caster, target, caster ? caster->getPosition() : Position(), damage, params);
}

void Combat::doCombatHealth(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const Position &origin, CombatDamage &damage, const CombatParams &params) {
	bool canCombat = !params.aggressive || (caster != target && canDoCombatWithExpertPvp(caster, target, params.aggressive, getExpertPvpTargetActionKind(params)));
	if ((caster && target)
	    && (caster == target || canCombat)
	    && (params.impactEffect != CONST_ME_NONE)) {
		Combat::sendCombatEffect(caster, target->getPosition(), params.impactEffect);
	}

	if (target && params.combatType == COMBAT_HEALING) {
		if (caster && caster->isSummon() && caster != target) {
			if (!target->getPlayer()) {
				return;
			}
		}

		if (caster && caster->getPlayer() && target->getMonster()) {
			return;
		}

		if (target->isSummon() && caster && caster->getMonster() && caster != target) {
			const auto &targetMaster = target->getMaster();
			if (targetMaster && targetMaster->getPlayer()) {
				return;
			}
		}

		if (caster && caster->getPlayer() && target->isSummon()) {
			const auto &targetMaster = target->getMaster();
			if (targetMaster && targetMaster->getPlayer()) {
				return;
			}
		}

		if (caster && caster->getMonster() && target->getPlayer()) {
			return;
		}
	}

	std::shared_ptr<Player> sharedConservationTarget;
	CombatDamage sharedConservationDamage;
	const bool isSharedConservationSpell = damage.instantSpellName == "Heal Friend" || damage.instantSpellName == "Nature's Embrace";
	if (canCombat && !damage.sharedConservationSecondary && isSharedConservationSpell) {
		const auto &casterPlayer = caster ? caster->getPlayer() : nullptr;
		const auto &targetPlayer = target ? target->getPlayer() : nullptr;
		sharedConservationTarget = getSharedConservationTarget(casterPlayer, targetPlayer);
		if (sharedConservationTarget) {
			sharedConservationDamage = damage;
			sharedConservationDamage.sharedConservationSecondary = true;
			sharedConservationDamage.healingLink = 0;
		}
	}

	std::vector<std::shared_ptr<Creature>> affectedTargets;
	affectedTargets.push_back(target);
	applyExtensions(caster, affectedTargets, damage, params);

	if (canCombat) {
		if (params.aggressive && caster != target) {
			applyExpertPvpCombatSideEffects(getExpertPvpTargetActionKind(params), caster, target);
		}

		if (target && caster && params.distanceEffect != CONST_ANI_NONE) {
			addDistanceEffect(caster, origin, target->getPosition(), params.distanceEffect);
		}

		CombatHealthFunc(caster, target, params, &damage);
		if (sharedConservationTarget) {
			CombatParams sharedConservationParams;
			sharedConservationParams.combatType = COMBAT_HEALING;
			sharedConservationParams.origin = params.origin;
			sharedConservationParams.aggressive = false;
			doCombatHealth(caster, sharedConservationTarget, origin, sharedConservationDamage, sharedConservationParams);
		}

		if (params.targetCallback) {
			params.targetCallback->onTargetCombat(caster, target);
		}

		if (target && params.soundImpactEffect != SoundEffect_t::SILENCE) {
			g_game().sendDoubleSoundEffect(target->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
		} else if (target && params.soundCastEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(target->getPosition(), params.soundCastEffect, caster);
		}
	}
}

void Combat::doCombatHealth(const std::shared_ptr<Creature> &caster, const Position &position, const std::unique_ptr<AreaCombat> &area, CombatDamage &damage, const CombatParams &params) {
	const auto origin = caster ? caster->getPosition() : Position();
	CombatFunc(caster, origin, position, area, params, CombatHealthFunc, &damage);
}

void Combat::doCombatMana(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, CombatDamage &damage, const CombatParams &params) {
	doCombatMana(caster, target, caster ? caster->getPosition() : Position(), damage, params);
}

void Combat::doCombatMana(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const Position &origin, CombatDamage &damage, const CombatParams &params) {
	bool canCombat = !params.aggressive || (caster != target && canDoCombatWithExpertPvp(caster, target, params.aggressive, getExpertPvpTargetActionKind(params)));
	if ((caster && target)
	    && (caster == target || canCombat)
	    && (params.impactEffect != CONST_ME_NONE)) {
		Combat::sendCombatEffect(caster, target->getPosition(), params.impactEffect);
	}

	std::vector<std::shared_ptr<Creature>> affectedTargets;
	affectedTargets.push_back(target);
	applyExtensions(caster, affectedTargets, damage, params);

	if (canCombat) {
		if (params.aggressive && caster != target) {
			applyExpertPvpCombatSideEffects(getExpertPvpTargetActionKind(params), caster, target);
		}

		if (caster && target && params.distanceEffect != CONST_ANI_NONE) {
			addDistanceEffect(caster, origin, target->getPosition(), params.distanceEffect);
		}

		CombatManaFunc(caster, target, params, &damage);
		if (params.targetCallback) {
			params.targetCallback->onTargetCombat(caster, target);
		}

		if (target && params.soundImpactEffect != SoundEffect_t::SILENCE) {
			g_game().sendDoubleSoundEffect(target->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
		} else if (target && params.soundCastEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(target->getPosition(), params.soundCastEffect, caster);
		}
	}
}

void Combat::doCombatMana(const std::shared_ptr<Creature> &caster, const Position &position, const std::unique_ptr<AreaCombat> &area, CombatDamage &damage, const CombatParams &params) {
	const auto origin = caster ? caster->getPosition() : Position();
	CombatFunc(caster, origin, position, area, params, CombatManaFunc, &damage);
}

void Combat::doCombatCondition(const std::shared_ptr<Creature> &caster, const Position &position, const std::unique_ptr<AreaCombat> &area, const CombatParams &params) {
	const auto origin = caster ? caster->getPosition() : Position();
	CombatFunc(caster, origin, position, area, params, CombatConditionFunc, nullptr);
}

void Combat::doCombatCondition(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params) {
	bool canCombat = !params.aggressive || (caster != target && canDoCombatWithExpertPvp(caster, target, params.aggressive, getExpertPvpTargetActionKind(params)));
	if ((caster == target || canCombat) && params.impactEffect != CONST_ME_NONE) {
		Combat::sendCombatEffect(caster, target->getPosition(), params.impactEffect);
	}

	if (canCombat) {
		if (params.aggressive && caster != target) {
			applyExpertPvpCombatSideEffects(getExpertPvpTargetActionKind(params), caster, target);
		}

		if (caster && target && params.distanceEffect != CONST_ANI_NONE) {
			addDistanceEffect(caster, caster->getPosition(), target->getPosition(), params.distanceEffect);
		}

		CombatConditionFunc(caster, target, params, nullptr);
		if (params.targetCallback) {
			params.targetCallback->onTargetCombat(caster, target);
		}

		if (target && params.soundImpactEffect != SoundEffect_t::SILENCE) {
			g_game().sendDoubleSoundEffect(target->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
		} else if (target && params.soundCastEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(target->getPosition(), params.soundCastEffect, caster);
		}
	}
}

void Combat::doCombatDispel(const std::shared_ptr<Creature> &caster, const Position &position, const std::unique_ptr<AreaCombat> &area, const CombatParams &params) {
	const auto origin = caster ? caster->getPosition() : Position();
	CombatFunc(caster, origin, position, area, params, CombatDispelFunc, nullptr);
}

void Combat::doCombatDispel(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params) {
	bool canCombat = !params.aggressive || (caster != target && canDoCombatWithExpertPvp(caster, target, params.aggressive, getExpertPvpTargetActionKind(params)));
	if ((caster && target)
	    && (caster == target || canCombat)
	    && (params.impactEffect != CONST_ME_NONE)) {
		Combat::sendCombatEffect(caster, target->getPosition(), params.impactEffect);
	}

	if (canCombat) {
		if (params.aggressive && caster != target) {
			applyExpertPvpCombatSideEffects(getExpertPvpTargetActionKind(params), caster, target);
		}

		CombatDispelFunc(caster, target, params, nullptr);
		if (params.targetCallback) {
			params.targetCallback->onTargetCombat(caster, target);
		}

		if (target && caster && params.distanceEffect != CONST_ANI_NONE) {
			addDistanceEffect(caster, caster->getPosition(), target->getPosition(), params.distanceEffect);
		}

		if (target && params.soundImpactEffect != SoundEffect_t::SILENCE) {
			g_game().sendDoubleSoundEffect(target->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
		} else if (target && params.soundCastEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(target->getPosition(), params.soundCastEffect, caster);
		}
	}
}

[[maybe_unused]] void Combat::doCombatDefault(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const CombatParams &params) {
	doCombatDefault(caster, target, caster ? caster->getPosition() : Position(), params);
}

void Combat::doCombatDefault(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &target, const Position &origin, const CombatParams &params) {
	if (!params.aggressive || (caster != target && canDoCombatWithExpertPvp(caster, target, params.aggressive, getExpertPvpTargetActionKind(params)))) {
		if (params.aggressive && caster != target) {
			applyExpertPvpCombatSideEffects(getExpertPvpTargetActionKind(params), caster, target);
		}

		auto spectators = Spectators().find<Player>(target->getPosition(), true);

		CombatNullFunc(caster, target, params, nullptr);
		combatTileEffects(spectators.data(), caster, target->getTile(), params);

		if (params.targetCallback) {
			params.targetCallback->onTargetCombat(caster, target);
		}

		/*
		if (params.impactEffect != CONST_ME_NONE) {
		    g_game().addMagicEffect(target->getPosition(), params.impactEffect);
		}
		*/

		if (caster && params.distanceEffect != CONST_ANI_NONE) {
			addDistanceEffect(caster, origin, target->getPosition(), params.distanceEffect);
		}

		if (params.soundImpactEffect != SoundEffect_t::SILENCE) {
			g_game().sendDoubleSoundEffect(target->getPosition(), params.soundCastEffect, params.soundImpactEffect, caster);
		} else if (params.soundCastEffect != SoundEffect_t::SILENCE) {
			g_game().sendSingleSoundEffect(target->getPosition(), params.soundCastEffect, caster);
		}
	}
}

void Combat::setInstantSpellName(const std::string &value) {
	instantSpellName = value;
	updateSourceSpellType();
}

void Combat::setRuneSpellName(const std::string &value) {
	runeSpellName = value;
	updateSourceSpellType();
}

void Combat::updateSourceSpellType() {
	params.sourceSpellType = !instantSpellName.empty() ? SPELL_INSTANT : (!runeSpellName.empty() ? SPELL_RUNE : SPELL_UNDEFINED);
}

std::vector<std::pair<Position, std::vector<uint32_t>>> Combat::pickChainTargets(const std::shared_ptr<Creature> &caster, const CombatParams &params, uint8_t chainDistance, uint8_t maxTargets, uint8_t initialRange, bool aggressive, bool backtracking, const std::shared_ptr<Creature> &initialTarget /* = nullptr */) {
	Benchmark bm_pickChain;
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!caster) {
		return {};
	}

	std::vector<std::pair<Position, std::vector<uint32_t>>> resultMap;
	std::vector<std::shared_ptr<Creature>> targets;
	phmap::flat_hash_set<uint32_t> visited;
	visited.insert(caster->getID());

	if (initialTarget && initialTarget != caster) {
		targets.emplace_back(initialTarget);
		visited.insert(initialTarget->getID());
		resultMap.emplace_back(caster->getPosition(), std::vector<uint32_t> { initialTarget->getID() });
	} else {
		targets.emplace_back(caster);
		maxTargets++;
	}

	int backtrackingAttempts = 10;
	while (!targets.empty() && targets.size() <= maxTargets && backtrackingAttempts > 0) {
		auto currentTarget = targets.back();
		const bool acquiringInitialTarget = currentTarget == caster && resultMap.empty();
		const uint8_t searchRange = acquiringInitialTarget && initialRange != 0 ? initialRange : chainDistance;
		auto spectators = Spectators().find<Creature>(currentTarget->getPosition(), false, searchRange, searchRange, searchRange, searchRange);
		g_logger().debug("Combat::pickChainTargets: currentTarget: {}, spectators: {}", currentTarget->getName(), spectators.size());

		double closestDistance = std::numeric_limits<double>::max();
		std::shared_ptr<Creature> closestSpectator = nullptr;
		for (const auto &spectator : spectators) {
			if (!spectator || visited.contains(spectator->getID())) {
				continue;
			}
			if (!isValidChainTarget(caster, currentTarget, spectator, params, aggressive)) {
				visited.insert(spectator->getID());
				continue;
			}

			double distance = Position::getEuclideanDistance(currentTarget->getPosition(), spectator->getPosition());
			if (distance < closestDistance) {
				closestDistance = distance;
				closestSpectator = spectator;
			}
		}

		if (closestSpectator) {
			g_logger().trace("[{}] closestSpectator: {}", __FUNCTION__, closestSpectator->getName());

			bool found = false;
			for (auto &[pos, vec] : resultMap) {
				if (pos == currentTarget->getPosition()) {
					vec.emplace_back(closestSpectator->getID());
					found = true;
					break;
				}
			}
			if (!found) {
				resultMap.emplace_back(currentTarget->getPosition(), std::vector<uint32_t> { closestSpectator->getID() });
			}

			targets.emplace_back(closestSpectator);
			visited.insert(closestSpectator->getID());
			continue;
		}
		if (backtracking) {
			g_logger().debug("[{}] backtracking", __FUNCTION__);
			targets.pop_back();
			backtrackingAttempts--;
			continue;
		}
		break;
	}

	g_logger().debug("[{}] resultMap: {} in {} ms", __FUNCTION__, resultMap.size(), bm_pickChain.duration());
	return resultMap;
}

std::vector<std::pair<Position, std::vector<uint32_t>>> Combat::pickForkTargets(const std::shared_ptr<Creature> &caster, const CombatParams &params, uint8_t forkDistance, uint8_t maxTargets, uint8_t initialRange, bool aggressive, const std::shared_ptr<Creature> &requestedTarget) {
	if (!caster || maxTargets == 0 || forkDistance == 0 || initialRange == 0) {
		return {};
	}

	const auto isValidTarget = [&](const std::shared_ptr<Creature> &origin, const std::shared_ptr<Creature> &candidate) {
		return candidate && candidate != caster && isValidChainTarget(caster, origin, candidate, params, aggressive);
	};

	std::shared_ptr<Creature> initialTarget;
	if (requestedTarget && requestedTarget != caster && isValidTarget(caster, requestedTarget)) {
		initialTarget = requestedTarget;
	} else if (!requestedTarget || requestedTarget == caster) {
		double closestDistance = std::numeric_limits<double>::max();
		auto spectators = Spectators().find<Creature>(caster->getPosition(), false, initialRange, initialRange, initialRange, initialRange);
		for (const auto &spectator : spectators) {
			if (!isValidTarget(caster, spectator)) {
				continue;
			}

			const double distance = Position::getEuclideanDistance(caster->getPosition(), spectator->getPosition());
			if (distance < closestDistance || (distance == closestDistance && initialTarget && spectator->getID() < initialTarget->getID())) {
				closestDistance = distance;
				initialTarget = spectator;
			}
		}
	}

	if (!initialTarget) {
		return {};
	}

	std::vector<std::pair<Position, std::vector<uint32_t>>> resultMap;
	resultMap.emplace_back(caster->getPosition(), std::vector<uint32_t> { initialTarget->getID() });
	if (maxTargets == 1) {
		return resultMap;
	}

	auto spectators = Spectators().find<Creature>(initialTarget->getPosition(), false, forkDistance, forkDistance, forkDistance, forkDistance);
	std::vector<std::shared_ptr<Creature>> additionalTargets;
	additionalTargets.reserve(spectators.size());
	for (const auto &spectator : spectators) {
		if (spectator == initialTarget || !isValidTarget(initialTarget, spectator)) {
			continue;
		}
		additionalTargets.emplace_back(spectator);
	}

	std::sort(additionalTargets.begin(), additionalTargets.end(), [&initialTarget](const auto &left, const auto &right) {
		const double leftDistance = Position::getEuclideanDistance(initialTarget->getPosition(), left->getPosition());
		const double rightDistance = Position::getEuclideanDistance(initialTarget->getPosition(), right->getPosition());
		return leftDistance != rightDistance ? leftDistance < rightDistance : left->getID() < right->getID();
	});

	std::vector<uint32_t> additionalTargetIds;
	additionalTargetIds.reserve(std::min<size_t>(additionalTargets.size(), maxTargets - 1));
	for (const auto &additionalTarget : additionalTargets) {
		if (additionalTargetIds.size() >= maxTargets - 1) {
			break;
		}
		additionalTargetIds.emplace_back(additionalTarget->getID());
	}

	if (!additionalTargetIds.empty()) {
		resultMap.emplace_back(initialTarget->getPosition(), std::move(additionalTargetIds));
	}
	return resultMap;
}

bool Combat::isValidChainTarget(const std::shared_ptr<Creature> &caster, const std::shared_ptr<Creature> &currentTarget, const std::shared_ptr<Creature> &potentialTarget, const CombatParams &params, bool aggressive) {
	bool canCombat = canDoCombat(caster, potentialTarget, aggressive) == RETURNVALUE_NOERROR;
	bool pick = params.chainPickerCallback ? params.chainPickerCallback->onChainCombat(caster, potentialTarget) : true;
	bool hasSight = g_game().isSightClear(currentTarget->getPosition(), potentialTarget->getPosition(), true);
	return canCombat && pick && hasSight;
}

//**********************************************************//

ValueCallback::ValueCallback(formulaType_t initType) :
	type(initType) { }

uint32_t ValueCallback::getMagicLevelSkill(const std::shared_ptr<Player> &player, const CombatDamage &damage) const {
	if (!player) {
		return 0;
	}

	uint32_t magicLevelSkill = player->getMagicLevel();
	// Wheel of destiny
	if (player && player->wheel().getInstant("Runic Mastery") && damage.instantSpellName.empty()) {
		const std::shared_ptr<Spell> &spell = g_spells().getRuneSpellByName(damage.runeSpellName);
		// Rune conjuring spell have the same name as the rune item spell.
		const std::shared_ptr<InstantSpell> &conjuringSpell = g_spells().getInstantSpellByName(damage.runeSpellName);
		if (spell && conjuringSpell && conjuringSpell != spell && uniform_random(1, 100) <= 25) {
			uint32_t castResult = conjuringSpell->canCast(player) ? 20 : 10;
			magicLevelSkill += magicLevelSkill * castResult / 100;
		}
	}

	return magicLevelSkill + player->getSpecializedMagicLevel(damage.primary.type, true);
}

void ValueCallback::getMinMaxValues(const std::shared_ptr<Player> &player, CombatDamage &damage, bool useCharges) const {
	// onGetPlayerMinMaxValues(...)
	if (!LuaScriptInterface::reserveScriptEnv()) {
		g_logger().error("[ValueCallback::getMinMaxValues - Player {} formula {}] "
		                 "Call stack overflow. Too many lua script calls being nested.",
		                 player->getName(), fmt::underlying(type));
		return;
	}

	ScriptEnvironment* env = LuaScriptInterface::getScriptEnv();
	if (!env->setCallbackId(scriptId, scriptInterface)) {
		LuaScriptInterface::resetScriptEnv();
		return;
	}

	lua_State* L = scriptInterface->getLuaState();

	scriptInterface->pushFunction(scriptId);

	LuaScriptInterface::pushUserdata<Player>(L, player);
	LuaScriptInterface::setMetatable(L, -1, "Player");

	int16_t elementAttack = 0; // To calculate elemental damage after executing spell script and get real damage.
	int32_t attackValue = 7; // default start attack value
	int parameters = 1;
	bool shouldCalculateSecondaryDamage = false;

	switch (type) {
		case COMBAT_FORMULA_LEVELMAGIC: {
			// onGetPlayerMinMaxValues(player, level, maglevel)
			lua_pushnumber(L, player->getLevel());
			lua_pushnumber(L, getMagicLevelSkill(player, damage));
			parameters += 2;
			break;
		}

		case COMBAT_FORMULA_SKILL: {
			// onGetPlayerMinMaxValues(player, attackSkill, attackValue, attackFactor)
			const auto &tool = player->getWeapon();
			const auto &weapon = g_weapons().getWeapon(tool);
			int32_t attackSkill = 0;
			float attackFactor = 0;
			if (weapon) {
				shouldCalculateSecondaryDamage = weapon->calculateSkillFormula(player, attackSkill, attackValue, attackFactor, elementAttack, damage, useCharges);
			} else if (!tool && player->getPlayerVocationEnum() == VOCATION_MONK_CIP) {
				// An unarmed monk still fights with the fist skill and the default attack value.
				attackSkill = player->getSkillLevel(SKILL_FIST);
				attackFactor = player->getAttackFactor();
			}

			lua_pushnumber(L, attackSkill);
			lua_pushnumber(L, attackValue);
			lua_pushnumber(L, attackFactor);
			parameters += 3;
			break;
		}

		default: {
			g_logger().warn("[ValueCallback::getMinMaxValues] - Unknown callback type");
			LuaScriptInterface::resetScriptEnv();
			return;
		}
	}

	int size0 = lua_gettop(L);
	if (lua_pcall(L, parameters, 2, 0) != 0) {
		LuaScriptInterface::reportError(nullptr, LuaScriptInterface::popString(L));
	} else {
		int32_t defaultDmg = normal_random(
			LuaScriptInterface::getNumber<int32_t>(L, -2),
			LuaScriptInterface::getNumber<int32_t>(L, -1)
		);

		if (shouldCalculateSecondaryDamage) {
			double factor = static_cast<double>(elementAttack) / static_cast<double>(attackValue); // attack value here is phys dmg + element dmg
			int32_t elementDamage = std::round(defaultDmg * factor);
			int32_t physDmg = std::round(defaultDmg * (1.0 - factor));
			damage.primary.value = physDmg;
			damage.secondary.value = elementDamage;
		} else {
			damage.primary.value = defaultDmg;
			damage.secondary.type = COMBAT_NONE;
			damage.secondary.value = 0;
		}

		lua_pop(L, 2);
	}

	if ((lua_gettop(L) + parameters + 1) != size0) {
		LuaScriptInterface::reportError(nullptr, "Stack size changed!");
	}

	LuaScriptInterface::resetScriptEnv();
}

//**********************************************************//

void TileCallback::onTileCombat(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &tile) const {
	// onTileCombat(creature, pos)
	if (!LuaScriptInterface::reserveScriptEnv()) {
		g_logger().error("[TileCallback::onTileCombat - Creature {} type {} on tile x: {} y: {} z: {}] "
		                 "Call stack overflow. Too many lua script calls being nested.",
		                 creature->getName(), fmt::underlying(type), (tile->getPosition()).getX(), (tile->getPosition()).getY(), (tile->getPosition()).getZ());
		return;
	}

	ScriptEnvironment* env = LuaScriptInterface::getScriptEnv();
	if (!env->setCallbackId(scriptId, scriptInterface)) {
		LuaScriptInterface::resetScriptEnv();
		return;
	}

	lua_State* L = scriptInterface->getLuaState();

	scriptInterface->pushFunction(scriptId);
	if (creature) {
		LuaScriptInterface::pushUserdata<Creature>(L, creature);
		LuaScriptInterface::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}
	LuaScriptInterface::pushPosition(L, tile->getPosition());

	scriptInterface->callFunction(2);
}

//**********************************************************//

void TargetCallback::onTargetCombat(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) const {
	// onTargetCombat(creature, target)
	if (!LuaScriptInterface::reserveScriptEnv()) {
		g_logger().error("[TargetCallback::onTargetCombat - Creature {}] "
		                 "Call stack overflow. Too many lua script calls being nested.",
		                 creature->getName());
		return;
	}

	ScriptEnvironment* env = LuaScriptInterface::getScriptEnv();
	if (!env->setCallbackId(scriptId, scriptInterface)) {
		LuaScriptInterface::resetScriptEnv();
		return;
	}

	lua_State* L = scriptInterface->getLuaState();

	scriptInterface->pushFunction(scriptId);

	if (creature) {
		LuaScriptInterface::pushUserdata<Creature>(L, creature);
		LuaScriptInterface::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}

	if (target) {
		LuaScriptInterface::pushUserdata<Creature>(L, target);
		LuaScriptInterface::setCreatureMetatable(L, -1, target);
	} else {
		lua_pushnil(L);
	}

	int size0 = lua_gettop(L);

	if (lua_pcall(L, 2, 0 /*nReturnValues*/, 0) != 0) {
		LuaScriptInterface::reportError(nullptr, LuaScriptInterface::popString(L));
	}

	if ((lua_gettop(L) + 2 /*nParams*/ + 1) != size0) {
		LuaScriptInterface::reportError(nullptr, "Stack size changed!");
	}

	LuaScriptInterface::resetScriptEnv();
}

//**********************************************************//

ChainCallback::ChainCallback(const uint8_t &chainTargets, const uint8_t &chainDistance, const bool &backtracking, const bool &fanOut, const uint8_t &initialRange, const uint8_t &damageReduction) :
	m_chainDistance(chainDistance), m_chainTargets(chainTargets), m_initialRange(initialRange), m_damageReduction(damageReduction), m_backtracking(backtracking), m_fanOut(fanOut) { }

bool ChainCallback::getChainValues(const std::shared_ptr<Creature> &creature, uint8_t &maxTargets, uint8_t &chainDistance, bool &backtracking, bool &fanOut, uint8_t &initialRange, uint8_t &damageReduction) {
	if (m_fromLua) {
		return onChainCombat(creature, maxTargets, chainDistance, backtracking, fanOut, initialRange, damageReduction);
	}

	if (m_chainTargets && m_chainDistance) {
		maxTargets = m_chainTargets;
		chainDistance = m_chainDistance;
		backtracking = m_backtracking;
		fanOut = m_fanOut;
		initialRange = m_initialRange;
		damageReduction = m_damageReduction;
	}
	return true;
}

void ChainCallback::setFromLua(bool fromLua) {
	m_fromLua = fromLua;
}

bool ChainCallback::onChainCombat(const std::shared_ptr<Creature> &creature, uint8_t &maxTargets, uint8_t &chainDistance, bool &backtracking, bool &fanOut, uint8_t &initialRange, uint8_t &damageReduction) const {
	// onChainCombat(creature)
	if (!LuaScriptInterface::reserveScriptEnv()) {
		g_logger().error("[ChainCallback::onTargetCombat - Creature {}] "
		                 "Call stack overflow. Too many lua script calls being nested.",
		                 creature->getName());
		return false;
	}

	ScriptEnvironment* env = LuaScriptInterface::getScriptEnv();
	if (!env->setCallbackId(scriptId, scriptInterface)) {
		LuaScriptInterface::resetScriptEnv();
		return false;
	}

	lua_State* L = scriptInterface->getLuaState();

	scriptInterface->pushFunction(scriptId);

	if (creature) {
		LuaScriptInterface::pushUserdata<Creature>(L, creature);
		LuaScriptInterface::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}

	int size0 = lua_gettop(L);
	if (lua_pcall(L, 1, 6 /*nReturnValues*/, 0) != 0) {
		LuaScriptInterface::reportError(nullptr, LuaScriptInterface::popString(L));
		LuaScriptInterface::resetScriptEnv();
		return false;
	}
	maxTargets = LuaScriptInterface::getNumber<uint8_t>(L, -6);
	chainDistance = LuaScriptInterface::getNumber<uint8_t>(L, -5);
	backtracking = LuaScriptInterface::getBoolean(L, -4);
	fanOut = LuaScriptInterface::getBoolean(L, -3);
	initialRange = LuaScriptInterface::getNumber<uint8_t>(L, -2);
	damageReduction = LuaScriptInterface::getNumber<uint8_t>(L, -1);
	lua_pop(L, 6);

	if ((lua_gettop(L) + 1 /*nParams*/ + 1) != size0) {
		LuaScriptInterface::reportError(nullptr, "Stack size changed!");
	}

	LuaScriptInterface::resetScriptEnv();
	return true;
}

bool ChainPickerCallback::onChainCombat(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) const {
	// onChainCombat(creature, target)
	if (!LuaScriptInterface::reserveScriptEnv()) {
		g_logger().error("[ChainPickerCallback::onTargetCombat - Creature {}] "
		                 "Call stack overflow. Too many lua script calls being nested.",
		                 creature->getName());
		return false;
	}

	ScriptEnvironment* env = LuaScriptInterface::getScriptEnv();
	if (!env->setCallbackId(scriptId, scriptInterface)) {
		LuaScriptInterface::resetScriptEnv();
		return false;
	}

	lua_State* L = scriptInterface->getLuaState();

	scriptInterface->pushFunction(scriptId);

	if (creature) {
		LuaScriptInterface::pushUserdata<Creature>(L, creature);
		LuaScriptInterface::setCreatureMetatable(L, -1, creature);
	} else {
		lua_pushnil(L);
	}

	if (target) {
		LuaScriptInterface::pushUserdata<Creature>(L, target);
		LuaScriptInterface::setCreatureMetatable(L, -1, target);
	} else {
		lua_pushnil(L);
	}

	int size0 = lua_gettop(L);
	if (lua_pcall(L, 2, 1 /*nReturnValues*/, 0) != 0) {
		LuaScriptInterface::reportError(nullptr, LuaScriptInterface::popString(L));
		LuaScriptInterface::resetScriptEnv();
		return false;
	}
	const bool result = LuaScriptInterface::getBoolean(L, -1);
	lua_pop(L, 1);

	if ((lua_gettop(L) + 2 /*nParams*/ + 1) != size0) {
		LuaScriptInterface::reportError(nullptr, "Stack size changed!");
	}

	LuaScriptInterface::resetScriptEnv();
	return result;
}

//**********************************************************//

void AreaCombat::clear() {
	std::ranges::fill(areas, nullptr);
}

std::unique_ptr<AreaCombat> AreaCombat::clone() const {
	return std::make_unique<AreaCombat>(*this);
}

AreaCombat::AreaCombat(const AreaCombat &rhs) {
	hasExtArea = rhs.hasExtArea;
	for (uint_fast8_t i = 0; i <= Direction::DIRECTION_LAST; ++i) {
		if (const auto &area = rhs.areas[i]) {
			areas[i] = area->clone();
		}
	}
}

AreaCombat::~AreaCombat() {
	clear();
}

void AreaCombat::getList(const Position &centerPos, const Position &targetPos, std::vector<std::shared_ptr<Tile>> &list, const Direction dir) const {
	auto casterPos = getNextPosition(dir, targetPos);

	const std::unique_ptr<MatrixArea> &area = getArea(centerPos, targetPos);
	if (!area) {
		return;
	}

	uint32_t centerY;
	uint32_t centerX;
	area->getCenter(centerY, centerX);

	const uint32_t rows = area->getRows();
	const uint32_t cols = area->getCols();

	list.reserve(rows * cols);
	Position tmpPos(targetPos.x - centerX, targetPos.y - centerY, targetPos.z);

	for (uint32_t y = 0; y < rows; ++y) {
		for (uint32_t x = 0; x < cols; ++x) {
			if (area->getValue(y, x) != 0) {
				std::shared_ptr<Tile> tile = g_game().map.getTile(tmpPos);
				if (tile && tile->hasFlag(TILESTATE_FLOORCHANGE)) {
					++tmpPos.x;
					continue;
				}

				if (g_game().isSightClear(casterPos, tmpPos, true)) {
					list.emplace_back(g_game().map.getOrCreateTile(tmpPos));
				}
			}
			++tmpPos.x;
		}
		++tmpPos.y;
		tmpPos.x -= cols;
	}
}

void AreaCombat::getBeamMasteryList(const Position &centerPos, const Position &targetPos, std::vector<std::shared_ptr<Tile>> &list, const Direction dir) const {
	const std::unique_ptr<MatrixArea> &area = getArea(centerPos, targetPos);
	if (!area) {
		return;
	}

	std::array<std::pair<int32_t, int32_t>, 2> offsets;
	switch (getAreaDirection(centerPos, targetPos)) {
		case DIRECTION_NORTH:
		case DIRECTION_SOUTH:
			offsets = { std::pair { -1, 0 }, std::pair { 1, 0 } };
			break;
		case DIRECTION_EAST:
		case DIRECTION_WEST:
			offsets = { std::pair { 0, -1 }, std::pair { 0, 1 } };
			break;
		case DIRECTION_NORTHWEST:
			offsets = { std::pair { 1, 0 }, std::pair { 0, 1 } };
			break;
		case DIRECTION_NORTHEAST:
			offsets = { std::pair { -1, 0 }, std::pair { 0, 1 } };
			break;
		case DIRECTION_SOUTHWEST:
			offsets = { std::pair { 1, 0 }, std::pair { 0, -1 } };
			break;
		case DIRECTION_SOUTHEAST:
			offsets = { std::pair { -1, 0 }, std::pair { 0, -1 } };
			break;
		default:
			return;
	}

	uint32_t centerY;
	uint32_t centerX;
	area->getCenter(centerY, centerX);

	const uint32_t rows = area->getRows();
	const uint32_t cols = area->getCols();
	const int32_t originX = static_cast<int32_t>(targetPos.x) - static_cast<int32_t>(centerX);
	const int32_t originY = static_cast<int32_t>(targetPos.y) - static_cast<int32_t>(centerY);

	std::vector<Position> centralPositions;
	centralPositions.reserve(rows * cols);
	std::unordered_set<Position> centralPositionSet;
	centralPositionSet.reserve(rows * cols);
	for (uint32_t y = 0; y < rows; ++y) {
		for (uint32_t x = 0; x < cols; ++x) {
			if (!area->getValue(y, x)) {
				continue;
			}

			const int32_t positionX = originX + static_cast<int32_t>(x);
			const int32_t positionY = originY + static_cast<int32_t>(y);
			if (positionX < 0 || positionY < 0 || positionX > std::numeric_limits<uint16_t>::max() || positionY > std::numeric_limits<uint16_t>::max()) {
				continue;
			}

			Position position(static_cast<uint16_t>(positionX), static_cast<uint16_t>(positionY), targetPos.z);
			centralPositions.emplace_back(position);
			centralPositionSet.emplace(position);
		}
	}

	const Position casterPos = getNextPosition(dir, targetPos);
	std::unordered_set<Position> adjacentPositionSet;
	adjacentPositionSet.reserve(centralPositions.size() * offsets.size());
	for (const auto &centralPosition : centralPositions) {
		for (const auto &[offsetX, offsetY] : offsets) {
			const int32_t positionX = static_cast<int32_t>(centralPosition.x) + offsetX;
			const int32_t positionY = static_cast<int32_t>(centralPosition.y) + offsetY;
			if (positionX < 0 || positionY < 0 || positionX > std::numeric_limits<uint16_t>::max() || positionY > std::numeric_limits<uint16_t>::max()) {
				continue;
			}

			Position position(static_cast<uint16_t>(positionX), static_cast<uint16_t>(positionY), targetPos.z);
			if (position == centerPos || centralPositionSet.contains(position) || !adjacentPositionSet.emplace(position).second) {
				continue;
			}

			const auto &tile = g_game().map.getTile(position);
			if (tile && tile->hasFlag(TILESTATE_FLOORCHANGE)) {
				continue;
			}

			if (g_game().isSightClear(casterPos, position, true)) {
				list.emplace_back(g_game().map.getOrCreateTile(position));
			}
		}
	}
}

void AreaCombat::copyArea(const std::unique_ptr<MatrixArea> &input, const std::unique_ptr<MatrixArea> &output, MatrixOperation_t op) const {
	uint32_t centerY, centerX;
	input->getCenter(centerY, centerX);

	if (op == MATRIXOPERATION_COPY) {
		for (uint32_t y = 0; y < input->getRows(); ++y) {
			for (uint32_t x = 0; x < input->getCols(); ++x) {
				(*output)[y][x] = (*input)[y][x];
			}
		}

		output->setCenter(centerY, centerX);
	} else if (op == MATRIXOPERATION_MIRROR) {
		for (uint32_t y = 0; y < input->getRows(); ++y) {
			uint32_t rx = 0;
			for (int32_t x = input->getCols(); --x >= 0;) {
				(*output)[y][rx++] = (*input)[y][x];
			}
		}

		output->setCenter(centerY, (input->getRows() - 1) - centerX);
	} else if (op == MATRIXOPERATION_FLIP) {
		for (uint32_t x = 0; x < input->getCols(); ++x) {
			uint32_t ry = 0;
			for (int32_t y = input->getRows(); --y >= 0;) {
				(*output)[ry++][x] = (*input)[y][x];
			}
		}

		output->setCenter((input->getCols() - 1) - centerY, centerX);
	} else {
		// rotation
		int32_t rotateCenterX = (output->getCols() / 2) - 1;
		int32_t rotateCenterY = (output->getRows() / 2) - 1;
		int32_t angle;

		switch (op) {
			case MATRIXOPERATION_ROTATE90:
				angle = 90;
				break;

			case MATRIXOPERATION_ROTATE180:
				angle = 180;
				break;

			case MATRIXOPERATION_ROTATE270:
				angle = 270;
				break;

			default:
				angle = 0;
				break;
		}

		double angleRad = M_PI * angle / 180.0;

		double a = std::cos(angleRad);
		double b = -std::sin(angleRad);
		double c = std::sin(angleRad);
		double d = std::cos(angleRad);

		const uint32_t rows = input->getRows();
		for (uint32_t x = 0, cols = input->getCols(); x < cols; ++x) {
			for (uint32_t y = 0; y < rows; ++y) {
				// calculate new coordinates using rotation center
				int32_t newX = x - centerX;
				int32_t newY = y - centerY;

				// perform rotation
				auto rotatedX = static_cast<int32_t>(round(newX * a + newY * b));
				auto rotatedY = static_cast<int32_t>(round(newX * c + newY * d));

				// write in the output matrix using rotated coordinates
				(*output)[rotatedY + rotateCenterY][rotatedX + rotateCenterX] = (*input)[y][x];
			}
		}

		output->setCenter(rotateCenterY, rotateCenterX);
	}
}

Direction AreaCombat::getAreaDirection(const Position &centerPos, const Position &targetPos) const {
	int32_t dx = Position::getOffsetX(targetPos, centerPos);
	int32_t dy = Position::getOffsetY(targetPos, centerPos);

	Direction dir;
	if (dx < 0) {
		dir = DIRECTION_WEST;
	} else if (dx > 0) {
		dir = DIRECTION_EAST;
	} else if (dy < 0) {
		dir = DIRECTION_NORTH;
	} else {
		dir = DIRECTION_SOUTH;
	}

	if (hasExtArea) {
		if (dx < 0 && dy < 0) {
			dir = DIRECTION_NORTHWEST;
		} else if (dx > 0 && dy < 0) {
			dir = DIRECTION_NORTHEAST;
		} else if (dx < 0 && dy > 0) {
			dir = DIRECTION_SOUTHWEST;
		} else if (dx > 0 && dy > 0) {
			dir = DIRECTION_SOUTHEAST;
		}
	}

	return dir;
}

const std::unique_ptr<MatrixArea> &AreaCombat::getArea(const Position &centerPos, const Position &targetPos) const {
	return areas[getAreaDirection(centerPos, targetPos)];
}

std::unique_ptr<MatrixArea> AreaCombat::createArea(const std::list<uint32_t> &list, uint32_t rows) {
	uint32_t cols;
	if (rows == 0) {
		cols = 0;
	} else {
		cols = list.size() / rows;
	}

	auto area = std::make_unique<MatrixArea>(rows, cols);

	uint32_t x = 0;
	uint32_t y = 0;

	for (uint32_t value : list) {
		if (value == 1 || value == 3) {
			area->setValue(y, x, true);
		}

		if (value == 2 || value == 3) {
			area->setCenter(y, x);
		}

		++x;

		if (cols == x) {
			x = 0;
			++y;
		}
	}
	return area;
}

void AreaCombat::setupArea(const std::list<uint32_t> &list, const uint32_t rows) {
	auto northArea = createArea(list, rows);

	const uint32_t maxOutput = std::max<uint32_t>(northArea->getCols(), northArea->getRows()) * 2;

	auto southArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(northArea, southArea, MATRIXOPERATION_ROTATE180);

	auto eastArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(northArea, eastArea, MATRIXOPERATION_ROTATE90);

	auto westArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(northArea, westArea, MATRIXOPERATION_ROTATE270);

	areas[DIRECTION_NORTH] = std::move(northArea);
	areas[DIRECTION_SOUTH] = std::move(southArea);
	areas[DIRECTION_EAST] = std::move(eastArea);
	areas[DIRECTION_WEST] = std::move(westArea);
}

void AreaCombat::setupArea(int32_t length, int32_t spread) {
	std::list<uint32_t> list;

	uint32_t rows = length;
	int32_t cols = 1;

	if (spread != 0) {
		cols = ((length - (length % spread)) / spread) * 2 + 1;
	}

	int32_t colSpread = cols;

	for (uint32_t y = 1; y <= rows; ++y) {
		int32_t mincol = cols - colSpread + 1;
		int32_t maxcol = cols - (cols - colSpread);

		for (int32_t x = 1; x <= cols; ++x) {
			if (y == rows && x == ((cols - (cols % 2)) / 2) + 1) {
				list.emplace_back(3);
			} else if (x >= mincol && x <= maxcol) {
				list.emplace_back(1);
			} else {
				list.emplace_back(0);
			}
		}

		if (spread > 0 && y % spread == 0) {
			--colSpread;
		}
	}

	setupArea(list, rows);
}

void AreaCombat::setupArea(int32_t radius) {
	int32_t area[13][13] = {
		{ 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 8, 8, 7, 8, 8, 0, 0, 0, 0 },
		{ 0, 0, 0, 8, 7, 6, 6, 6, 7, 8, 0, 0, 0 },
		{ 0, 0, 8, 7, 6, 5, 5, 5, 6, 7, 8, 0, 0 },
		{ 0, 8, 7, 6, 5, 4, 4, 4, 5, 6, 7, 8, 0 },
		{ 0, 8, 6, 5, 4, 3, 2, 3, 4, 5, 6, 8, 0 },
		{ 8, 7, 6, 5, 4, 2, 1, 2, 4, 5, 6, 7, 8 },
		{ 0, 8, 6, 5, 4, 3, 2, 3, 4, 5, 6, 8, 0 },
		{ 0, 8, 7, 6, 5, 4, 4, 4, 5, 6, 7, 8, 0 },
		{ 0, 0, 8, 7, 6, 5, 5, 5, 6, 7, 8, 0, 0 },
		{ 0, 0, 0, 8, 7, 6, 6, 6, 7, 8, 0, 0, 0 },
		{ 0, 0, 0, 0, 8, 8, 7, 8, 8, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0 }
	};

	std::list<uint32_t> list;

	for (auto &row : area) {
		for (int cell : row) {
			if (cell == 1) {
				list.emplace_back(3);
			} else if (cell > 0 && cell <= radius) {
				list.emplace_back(1);
			} else {
				list.emplace_back(0);
			}
		}
	}

	setupArea(list, 13);
}

void AreaCombat::setupExtArea(const std::list<uint32_t> &list, uint32_t rows) {
	if (list.empty()) {
		return;
	}

	hasExtArea = true;

	// NORTH-WEST
	auto nwArea = createArea(list, rows);

	const uint32_t maxOutput = std::max<uint32_t>(nwArea->getCols(), nwArea->getRows()) * 2;

	// NORTH-EAST
	auto neArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(nwArea, neArea, MATRIXOPERATION_MIRROR);

	// SOUTH-WEST
	auto swArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(nwArea, swArea, MATRIXOPERATION_FLIP);

	// SOUTH-EAST
	auto seArea = std::make_unique<MatrixArea>(maxOutput, maxOutput);
	copyArea(swArea, seArea, MATRIXOPERATION_MIRROR);

	areas[DIRECTION_NORTHWEST] = std::move(nwArea);
	areas[DIRECTION_SOUTHWEST] = std::move(swArea);
	areas[DIRECTION_NORTHEAST] = std::move(neArea);
	areas[DIRECTION_SOUTHEAST] = std::move(seArea);
}

//**********************************************************//

void MagicField::onStepInField(const std::shared_ptr<Creature> &creature) {
	// remove magic walls/wild growth
	const auto expertFieldContext = ExpertPvp::isEnabled() ? ExpertPvp::getFieldContext(static_self_cast<Item>()) : ExpertFieldContext {};
	const bool expertPvpOwnedField = expertFieldContext.ownerGuid != 0 && expertFieldContext.ownerWasPlayerOrSummon;
	const bool removableNoPvpMagicWall = !isBlocking() && g_game().getWorldType() == WORLD_TYPE_NO_PVP && id == ITEM_MAGICWALL_SAFE;
	const bool removableSafeField = removableNoPvpMagicWall || id == ITEM_WILDGROWTH_SAFE;
	if (!expertPvpOwnedField && removableSafeField) {
		if (!creature->isInGhostMode()) {
			g_game().internalRemoveItem(static_self_cast<Item>(), 1);
		}

		return;
	}

	const ItemType &it = items[getID()];
	if (it.conditionDamage) {
		const auto &conditionCopy = it.conditionDamage->clone();
		if (const auto &conditionDamage = conditionCopy->dynamic_self_cast<ConditionDamage>()) {
			conditionDamage->setSourceSpellType(sourceSpellType);
		}
		if (applyExpertPvpFieldDamage(getMagicField(), conditionCopy, creature)) {
			return;
		}

		auto ownerId = getOwnerId();
		if (ownerId) {
			bool harmfulField = true;
			const auto &itemTile = getTile();
			if (g_game().getWorldType() == WORLD_TYPE_NO_PVP || (itemTile && itemTile->hasFlag(TILESTATE_NOPVPZONE))) {
				const auto &ownerPlayer = g_game().getPlayerByGUID(ownerId);
				if (ownerPlayer) {
					harmfulField = false;
				}
				const auto &ownerCreature = g_game().getCreatureByID(ownerId);
				if (ownerCreature) {
					if (ownerCreature->getPlayer() || (ownerCreature->isSummon() && ownerCreature->getMaster()->getPlayer())) {
						harmfulField = false;
					}
				}
			}

			const auto &targetPlayer = creature->getPlayer();
			if (targetPlayer) {
				const auto &attackerPlayer = g_game().getPlayerByID(ownerId);
				if (attackerPlayer) {
					if (Combat::isProtected(attackerPlayer, targetPlayer)) {
						harmfulField = false;
					}
				}
			}

			if (!harmfulField || (OTSYS_TIME() - createTime <= 5000) || creature->hasBeenAttacked(ownerId)) {
				conditionCopy->setParam(CONDITION_PARAM_OWNER, ownerId);
			}
		}

		creature->addCondition(conditionCopy);
	}
}

void Combat::applyExtensions(const std::shared_ptr<Creature> &caster, const std::vector<std::shared_ptr<Creature>> targets, CombatDamage &damage, const CombatParams &params) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	damage.suppressCharms = damage.suppressCharms || params.suppressCharms;
	if (damage.extension || !caster) {
		return;
	}

	const auto &player = caster->getPlayer();
	const auto &monster = caster->getMonster();
	if (damage.primary.type == COMBAT_HEALING) {
		if (!player || !player->wheel().getInstant("Blessing of the Grove")) {
			return;
		}

		uint16_t criticalChance = player->getSkillLevel(SKILL_CRITICAL_HIT_CHANCE) + player->getBaseCritical().chance * 10000;
		int32_t criticalDamage = player->getSkillLevel(SKILL_CRITICAL_HIT_DAMAGE) + player->getBaseCritical().damage * 10000;
		criticalChance += static_cast<uint16_t>(damage.criticalChance);
		criticalDamage += damage.criticalDamage;

		if (criticalChance == 0 || uniform_random(1, 10000) > criticalChance) {
			return;
		}

		const double criticalMultiplier = 1.0 + static_cast<double>(criticalDamage) / 10000.0;
		CombatDamage criticalHealing = damage;
		criticalHealing.critical = true;
		criticalHealing.primary.value *= criticalMultiplier;
		criticalHealing.secondary.value *= criticalMultiplier;

		if (targets.size() == 1) {
			damage = criticalHealing;
		} else {
			for (const auto &target : targets) {
				target->setCombatDamage(criticalHealing);
			}
		}
		return;
	}

	if (player) {
		const bool isAutoAttack = params.origin == ORIGIN_MELEE || params.origin == ORIGIN_RANGED || params.origin == ORIGIN_FIST;
		const auto primaryTarget = player->getAttackedCreature();
		const auto canApplyOffensiveCharm = [&](const std::shared_ptr<Creature> &target) {
			return !damage.suppressCharms && (!isAutoAttack || target == primaryTarget);
		};

		uint16_t baseChance = player->getSkillLevel(SKILL_CRITICAL_HIT_CHANCE) + player->getBaseCritical().chance * 10000;
		int32_t baseBonus = player->getSkillLevel(SKILL_CRITICAL_HIT_DAMAGE) + player->getBaseCritical().damage * 10000;

		uint16_t lowBlowRaceid = damage.suppressCharms ? 0 : player->parseRacebyCharm(CHARM_LOW);
		uint16_t savageBlowRaceid = damage.suppressCharms ? 0 : player->parseRacebyCharm(CHARM_SAVAGE);

		player->weaponProficiency().applyAutoAttackCritical(damage);
		player->weaponProficiency().applyRunesCritical(damage, params.aggressive);
		player->weaponProficiency().applyElementCritical(damage);

		baseBonus += damage.criticalDamage;
		baseChance += static_cast<uint16_t>(damage.criticalChance);

		bool canApplyCritical = false;
		std::unordered_map<uint16_t, bool> lowBlowCrits;
		canApplyCritical = (baseChance != 0 && uniform_random(1, 10000) <= baseChance);

		bool canApplyFatal = false;
		if (const auto &playerWeapon = player->getInventoryItem(CONST_SLOT_LEFT); playerWeapon && playerWeapon->getTier() > 0) {
			double fatalChance = playerWeapon->getFatalChance();
			if (const auto &playerBoots = player->getInventoryItem(CONST_SLOT_FEET); playerBoots && playerBoots->getTier()) {
				fatalChance *= 1 + (playerBoots->getAmplificationChance() / 100);
			}
			canApplyFatal = (fatalChance > 0 && uniform_random(0, 10000) / 100.0 < fatalChance);
		}

		if (!canApplyCritical && lowBlowRaceid != 0) {
			const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_LOW);
			if (charm) {
				auto charmTier = player->getCharmTier(CHARM_LOW);
				const uint16_t lowBlowChance = static_cast<uint16_t>(std::clamp<int32_t>(
					static_cast<int32_t>(baseChance) + (static_cast<int32_t>(charm->chance[charmTier]) + player->getCharmChanceModifier()) * 100,
					0,
					10000
				));

				for (const auto &target : targets) {
					if (!canApplyOffensiveCharm(target)) {
						continue;
					}

					const auto &targetMonster = target->getMonster();
					if (!targetMonster) {
						continue;
					}

					const auto &mType = g_monsters().getMonsterType(targetMonster->getName());
					if (!mType) {
						continue;
					}

					uint16_t raceId = mType->info.raceid;

					if (raceId == lowBlowRaceid) {
						if (!lowBlowCrits.contains(raceId)) {
							lowBlowCrits[raceId] = (lowBlowChance != 0 && uniform_random(1, 10000) <= lowBlowChance);
						}
					}
				}
			}
		}

		int32_t savageBlowBonus = baseBonus;
		if (savageBlowRaceid != 0) {
			const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_SAVAGE);
			if (charm) {
				auto charmTier = player->getCharmTier(CHARM_SAVAGE);
				savageBlowBonus += charm->chance[charmTier] * 100;
			}
		}

		bool isSingleCombat = targets.size() == 1;
		for (const auto &targetCreature : targets) {
			CombatDamage targetDamage = damage;
			targetDamage.suppressCharms = damage.suppressCharms || (isAutoAttack && targetCreature != primaryTarget);
			int32_t finalBonus = baseBonus;
			bool isTargetCritical = canApplyCritical;

			const auto &targetMonster = targetCreature->getMonster();
			if (targetMonster) {
				const auto &mType = g_monsters().getMonsterType(targetMonster->getName());
				if (!mType) {
					continue;
				}

				uint16_t raceId = mType->info.raceid;

				if (canApplyOffensiveCharm(targetCreature) && !canApplyCritical && lowBlowCrits.contains(raceId) && lowBlowCrits[raceId]) {
					isTargetCritical = true;
				}

				if (canApplyOffensiveCharm(targetCreature) && raceId == savageBlowRaceid) {
					finalBonus = savageBlowBonus;
				}
			}

			double targetMultiplier = 1.0 + static_cast<double>(finalBonus) / 10000.0;

			if (isTargetCritical) {
				targetDamage.critical = true;
				targetDamage.primary.value *= targetMultiplier;
				targetDamage.secondary.value *= targetMultiplier;
			}

			if (canApplyFatal) {
				targetDamage.fatal = true;
				targetDamage.primary.value += static_cast<int32_t>(std::round(targetDamage.primary.value * 0.6));
				targetDamage.secondary.value += static_cast<int32_t>(std::round(targetDamage.secondary.value * 0.6));
			}

			// If is single target, apply the damage directly
			if (isSingleCombat) {
				damage = targetDamage;
			} else {
				targetCreature->setCombatDamage(targetDamage);
			}
		}
	} else if (monster) {
		uint16_t baseChance = monster->getCriticalChance() * 100;
		int32_t baseBonus = monster->getCriticalDamage() * 100;
		baseBonus += damage.criticalDamage;
		double multiplier = 1.0 + static_cast<double>(baseBonus) / 10000;
		baseChance += static_cast<uint16_t>(damage.criticalChance);

		if (baseChance != 0 && uniform_random(1, 10000) <= baseChance) {
			damage.critical = true;
			damage.primary.value *= multiplier;
			damage.secondary.value *= multiplier;
		}

		damage.primary.value *= monster->getAttackMultiplier();
		damage.secondary.value *= monster->getAttackMultiplier();
	}
}

MagicField::MagicField(uint16_t type) :
	Item(type), createTime(OTSYS_TIME()) { }

void MagicField::setSourceSpellType(SpellType_t spellType) {
	sourceSpellType = spellType;
}

std::shared_ptr<MagicField> MagicField::getMagicField() {
	return static_self_cast<MagicField>();
}

bool MagicField::isReplaceable() const {
	return Item::items[getID()].replaceable;
}

CombatType_t MagicField::getCombatType() const {
	const ItemType &it = items[getID()];
	return it.combatType;
}

int32_t MagicField::getDamage() const {
	const ItemType &it = items[getID()];
	if (it.conditionDamage) {
		return it.conditionDamage->getTotalDamage();
	}
	return 0;
}

MatrixArea::MatrixArea(uint32_t initRows, uint32_t initCols) :
	centerX(0), centerY(0), rows(initRows), cols(initCols) {
	data_ = new bool*[rows];

	for (uint32_t row = 0; row < rows; ++row) {
		data_[row] = new bool[cols];

		for (uint32_t col = 0; col < cols; ++col) {
			data_[row][col] = false;
		}
	}
}

MatrixArea::MatrixArea(const MatrixArea &rhs) {
	centerX = rhs.centerX;
	centerY = rhs.centerY;
	rows = rhs.rows;
	cols = rhs.cols;

	data_ = new bool*[rows];

	for (uint32_t row = 0; row < rows; ++row) {
		data_[row] = new bool[cols];

		for (uint32_t col = 0; col < cols; ++col) {
			data_[row][col] = rhs.data_[row][col];
		}
	}
}

MatrixArea::~MatrixArea() {
	for (uint32_t row = 0; row < rows; ++row) {
		delete[] data_[row];
	}

	delete[] data_;
}

std::unique_ptr<MatrixArea> MatrixArea::clone() const {
	return std::make_unique<MatrixArea>(*this);
}

void MatrixArea::setValue(uint32_t row, uint32_t col, bool value) const {
	if (row < rows && col < cols) {
		data_[row][col] = value;
	} else {
		g_logger().error("[{}] Access exceeds the upper limit of memory block");
		throw std::out_of_range("Access exceeds the upper limit of memory block");
	}
}

bool MatrixArea::getValue(uint32_t row, uint32_t col) const {
	return data_[row][col];
}

void MatrixArea::setCenter(uint32_t y, uint32_t x) {
	centerX = x;
	centerY = y;
}

void MatrixArea::getCenter(uint32_t &y, uint32_t &x) const {
	x = centerX;
	y = centerY;
}

uint32_t MatrixArea::getRows() const {
	return rows;
}

uint32_t MatrixArea::getCols() const {
	return cols;
}
const bool* MatrixArea::operator[](uint32_t i) const {
	return data_[i];
}

bool* MatrixArea::operator[](uint32_t i) {
	return data_[i];
}
