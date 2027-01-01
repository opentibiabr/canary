/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/spell_cast.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/players/components/pvp/expert_pvp.hpp"
#include "creatures/players/components/wheel/player_wheel.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "enums/account_group_type.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <utility>
#endif

namespace {
	bool isGone(const std::shared_ptr<Creature> &creature) {
		return !creature || creature->isRemoved() || creature->getHealth() <= 0;
	}

	std::optional<ReturnValue> checkFloors(const Position &casterPosition, const Position &position) {
		if (casterPosition.z > position.z) {
			return RETURNVALUE_FIRSTGOUPSTAIRS;
		}
		if (casterPosition.z < position.z) {
			return RETURNVALUE_FIRSTGODOWNSTAIRS;
		}
		return std::nullopt;
	}

	void setNumber(LuaVariant &variant, uint32_t number) {
		variant.type = VARIANT_NUMBER;
		variant.number = number;
	}
}

SpellCast::SpellCast(const std::shared_ptr<Player> &player, const std::shared_ptr<InstantSpell> &spell) :
	m_player(player), m_spell(spell), m_instant(spell.get()) { }

SpellCast::SpellCast(const std::shared_ptr<Player> &player, const std::shared_ptr<RuneSpell> &spell) :
	m_player(player), m_spell(spell), m_rune(spell.get()) { }

bool SpellCast::castInstant(std::string &parameter, const Position* requestedPosition) {
	if (const auto refusal = check()) {
		return refuse(*refusal);
	}
	if (m_player->hasCondition(CONDITION_POWERLESS) && m_spell->getGroup() == SPELLGROUP_ATTACK) {
		return false;
	}

	Aim aim;
	aim.variant.instantName = m_spell->getName();
	if (const auto refusal = aimInstant(aim, parameter, requestedPosition)) {
		return refuse(*refusal);
	}
	if (!m_spell->getAllowOnSelf() && aim.namedPlayer && aim.namedPlayer->getName() == m_player->getName()) {
		return refuse({ .message = RETURNVALUE_NOTPOSSIBLE });
	}

	lockProtectionZone(aim.lockTarget);

	aim.variant.elementalSpellCast = m_player->createElementalSpellCastSnapshot(m_spell->getElement());
	aim.variant.instantSpellCastToken = m_player->beginInstantSpellCast(aim.originalTargetId);
	if (!m_instant->executeCastSpell(m_player, aim.variant)) {
		return false;
	}

	m_player->commitElementalSpellCast(aim.variant.elementalSpellCast);
	pay();
	if (m_spell->getStanceSlot() != StanceSlot_t::None) {
		m_player->toggleStance(m_spell->getSpellId());
	}
	return true;
}

bool SpellCast::useRune(const RuneUse &use) {
	if (const auto refusal = check()) {
		return refuse(*refusal);
	}
	if (use.toPosition.x != 0xFFFF) {
		if (const auto refusal = checkRunePosition(use.toPosition)) {
			return refuse(*refusal);
		}
	}
	// A rune whose function was refused still gets here, and the call reports it.
	if (!m_rune->isLoadedScriptId() || (m_player->hasCondition(CONDITION_POWERLESS) && m_spell->getGroup() == SPELLGROUP_ATTACK)) {
		return false;
	}

	LuaVariant variant;
	variant.runeName = m_spell->getName();
	std::shared_ptr<Creature> target;
	if (m_spell->getNeedTarget()) {
		target = use.creature;
		if (!target) {
			if (const auto &tile = g_game().map.getTile(use.toPosition)) {
				target = tile->getBottomVisibleCreature(m_player);
			}
		}
		setNumber(variant, target ? target->getID() : 0);
	} else {
		variant.type = VARIANT_POSITION;
		variant.pos = use.toPosition;
	}

	if (!m_rune->executeCastSpell(m_player, variant, use.isHotkey)) {
		return false;
	}

	pay();
	if (m_rune->hasCharges() && use.item && g_configManager().getBoolean(REMOVE_RUNE_CHARGES)) {
		const int32_t count = std::max<int32_t>(0, use.item->getItemCount() - 1);
		g_game().transformItem(use.item, use.item->getID(), count);
		m_player->updateSupplyTracker(use.item);
	}
	lockProtectionZone(target);
	return true;
}

bool SpellCast::refuse(const Refusal &refusal) const {
	if (refusal.startsCooldowns) {
		m_spell->applyCooldowns(m_player);
	}
	if (!refusal.failureText.empty()) {
		m_player->sendTextMessage(MESSAGE_FAILURE, std::string(refusal.failureText));
	} else if (refusal.message) {
		m_player->sendCancelMessage(*refusal.message);
	}
	if (refusal.puff) {
		g_game().addMagicEffect(m_player->getPosition(), CONST_ME_POFF);
	}
	return false;
}

std::optional<SpellCast::Refusal> SpellCast::check() const {
	if (m_player->hasFlag(PlayerFlags_t::CannotUseSpells)) {
		return Refusal {};
	}
	if (m_player->hasFlag(PlayerFlags_t::IgnoreSpellCheck)) {
		return std::nullopt;
	}
	if (const auto refusal = checkState()) {
		return refusal;
	}
	if (const auto refusal = checkResources()) {
		return refusal;
	}
	if (const auto refusal = checkPermission()) {
		return refusal;
	}
	return checkStacked();
}

std::optional<SpellCast::Refusal> SpellCast::checkState() const {
	if (m_player->hasCondition(CONDITION_FEARED)) {
		return Refusal { .failureText = "You are feared." };
	}
	if (!m_spell->isEnabled()) {
		return Refusal {};
	}

	if (m_spell->getAggressive()) {
		if ((m_spell->getRange() < 1 || !m_player->getAttackedCreature()) && m_player->getSkull() == SKULL_BLACK) {
			return Refusal { .message = RETURNVALUE_NOTPOSSIBLE };
		}
		if (m_player->hasCondition(CONDITION_PACIFIED)) {
			return Refusal { .message = RETURNVALUE_YOUAREEXHAUSTED, .puff = true };
		}
		if (!m_player->hasFlag(PlayerFlags_t::IgnoreProtectionZone) && m_player->getZoneType() == ZONE_PROTECTION) {
			return Refusal { .message = RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE };
		}
	}

	const auto secondaryGroup = m_spell->getSecondaryGroup();
	if (m_player->hasCondition(CONDITION_SPELLGROUPCOOLDOWN, m_spell->getGroup())
	    || m_player->hasCondition(CONDITION_SPELLCOOLDOWN, m_spell->getSpellId())
	    || (secondaryGroup != SPELLGROUP_NONE && m_player->hasCondition(CONDITION_SPELLGROUPCOOLDOWN, secondaryGroup))) {
		return Refusal { .message = RETURNVALUE_YOUAREEXHAUSTED, .puff = m_instant != nullptr };
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::checkResources() const {
	if (m_player->getLevel() < m_spell->getLevel()) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHLEVEL, .puff = true };
	}
	if (m_player->getMagicLevel() < m_spell->getMagicLevel()) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHMAGICLEVEL, .puff = true };
	}
	if (m_player->getMana() < m_spell->getManaCost(m_player) && !m_player->hasFlag(PlayerFlags_t::HasInfiniteMana)) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHMANA, .puff = true };
	}
	if (m_player->getSoul() < m_spell->getSoulCost() && !m_player->hasFlag(PlayerFlags_t::HasInfiniteSoul)) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHSOUL, .puff = true };
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::checkPermission() const {
	const bool learning = g_configManager().getBoolean(LEARN_SPELLS);
	if (m_instant && (learning || m_spell->getNeedLearn())) {
		if (!m_player->hasLearnedInstantSpell(m_spell->getName())) {
			return Refusal { .message = RETURNVALUE_YOUNEEDTOLEARNTHISSPELL, .puff = true };
		}
	} else if (!learning) {
		const auto &vocations = m_spell->getVocMap();
		if (!vocations.empty() && !vocations.contains(m_player->getVocationId()) && m_player->getGroup()->id < GROUP_TYPE_GAMEMASTER) {
			return Refusal { .message = RETURNVALUE_YOURVOCATIONCANNOTUSETHISSPELL, .puff = true };
		}
	}

	if (m_spell->getNeedWeapon()) {
		switch (m_player->getWeaponType()) {
			case WEAPON_FIST:
			case WEAPON_SWORD:
			case WEAPON_CLUB:
			case WEAPON_AXE:
				break;
			default:
				return Refusal { .message = RETURNVALUE_YOUNEEDAWEAPONTOUSETHISSPELL, .puff = true };
		}
	}
	if (m_spell->isPremium() && !m_player->isPremium()) {
		return Refusal { .message = RETURNVALUE_YOUNEEDPREMIUMACCOUNT, .puff = true };
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::checkStacked() const {
	if (g_game().getWorldType() != WORLD_TYPE_NO_PVP || m_player->isFirstOnStack()) {
		return std::nullopt;
	}
	// A player below the others can still use spells on their own character. The combat refuses such a spell when it has an area.
	if (m_instant && m_spell->getSelfTarget() && !m_spell->getAggressive()) {
		return std::nullopt;
	}

	const auto &namesake = g_spells().getInstantSpell(m_spell->getName());
	if ((namesake && !namesake->getNeedCasterTargetOrDirection()) || !m_spell->getNeedTarget()) {
		return Refusal { .message = RETURNVALUE_NOTPOSSIBLE };
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::aimInstant(Aim &aim, std::string &parameter, const Position* requestedPosition) const {
	if (requestedPosition) {
		if (!m_instant->getOptionalTarget()) {
			return Refusal { .message = RETURNVALUE_NOTPOSSIBLE };
		}
		return aimAtPosition(aim, *requestedPosition);
	}
	if (m_instant->getOptionalTarget()) {
		const auto &target = m_player->getAttackedCreature();
		if (isGone(target)) {
			return aimAtPosition(aim, m_player->getPosition());
		}
		aim.originalTargetId = target->getID();
		return aimAtPosition(aim, target->getPosition());
	}
	if (m_spell->getSelfTarget()) {
		aim.originalTargetId = m_player->getID();
		setNumber(aim.variant, m_player->getID());
		return std::nullopt;
	}
	if (m_spell->getNeedTarget() || m_instant->getNeedCasterTargetOrDirection()) {
		return aimAtCreature(aim, parameter);
	}
	if (m_instant->getHasParam()) {
		return aimAtText(aim, parameter);
	}
	return aimAhead(aim);
}

std::optional<SpellCast::Refusal> SpellCast::aimAtPosition(Aim &aim, const Position &position) const {
	aim.variant.type = VARIANT_POSITION;
	aim.variant.pos = position;
	if (!m_instant->canThrowTo(m_player->getPosition(), position)) {
		return Refusal { .message = RETURNVALUE_CREATUREISNOTREACHABLE, .puff = true };
	}
	return checkInstantPosition(position);
}

std::optional<SpellCast::Refusal> SpellCast::aimAtCreature(Aim &aim, std::string &parameter) const {
	const bool orDirection = m_instant->getNeedCasterTargetOrDirection();
	std::shared_ptr<Creature> target;

	if (m_instant->getHasParam()) {
		std::shared_ptr<Player> found;
		ReturnValue result = g_game().getPlayerByNameWildcard(parameter, found);
		// A hidden staff member is not there for the others, and the answer is the one of a player that is offline.
		if (found && found->isAccessPlayer() && !m_player->isAccessPlayer()) {
			found = nullptr;
			result = RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE;
		}
		if (found) {
			parameter = found->getName();
		}
		if (!isGone(found)) {
			aim.namedPlayer = found;
			target = found;
		} else if (!orDirection) {
			return Refusal { .message = result, .puff = true, .startsCooldowns = true };
		}
	} else {
		target = m_player->getAttackedCreature();
		if (isGone(target)) {
			if (!orDirection) {
				return Refusal { .message = RETURNVALUE_YOUCANONLYUSEITONCREATURES, .puff = true };
			}
			target = nullptr;
		}
	}

	if (!target) {
		aim.variant.type = VARIANT_POSITION;
		aim.variant.pos = Spells::getCasterPosition(m_player, m_player->getDirection());
		return checkInstantPosition(aim.variant.pos);
	}
	if (!m_instant->canThrowSpell(m_player, target)) {
		return Refusal { .message = RETURNVALUE_CREATUREISNOTREACHABLE, .puff = true };
	}

	aim.originalTargetId = target->getID();
	setNumber(aim.variant, target->getID());
	aim.lockTarget = std::move(target);
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::aimAtText(Aim &aim, std::string &parameter) const {
	if (m_instant->getHasPlayerNameParam()) {
		std::shared_ptr<Player> found;
		const ReturnValue result = g_game().getPlayerByNameWildcard(parameter, found);
		if (result != RETURNVALUE_NOERROR) {
			return Refusal { .message = result, .puff = true, .startsCooldowns = true };
		}
		// The text that was written does not reveal the name of a hidden staff member.
		if (!found->isAccessPlayer() || m_player->isAccessPlayer()) {
			parameter = found->getName();
		}
		aim.originalTargetId = found->getID();
		aim.namedPlayer = std::move(found);
	}

	aim.variant.type = VARIANT_STRING;
	aim.variant.text = parameter;
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::aimAhead(Aim &aim) const {
	Position position = m_player->getPosition();
	if (m_instant->getNeedDirection()) {
		Direction direction = m_player->getDirection();
		const auto &target = m_player->getAttackedCreature();
		if (!isGone(target) && m_player->getAimAtTargetSpells().contains(m_spell->getSpellId())) {
			direction = getPrimaryDirection(position, target->getPosition());
			aim.originalTargetId = target->getID();
		}
		position = getNextPosition(direction, position);
	}

	aim.variant.type = VARIANT_POSITION;
	aim.variant.pos = position;
	return checkInstantPosition(position);
}

std::optional<SpellCast::Refusal> SpellCast::checkInstantPosition(const Position &position) const {
	if (position.x == 0xFFFF) {
		return std::nullopt;
	}

	const auto &tile = g_game().map.getOrCreateTile(position);
	if (!tile) {
		g_logger().error("[Spell::playerInstantSpellCheck] - Invalid tile at position: {}, player: {}", position.toString(), m_player->getName());
		return Refusal { .message = RETURNVALUE_NOTPOSSIBLE, .puff = true };
	}
	if ((m_spell->getBlockingCreature() && tile->getBottomVisibleCreature(m_player)) || (m_spell->getBlockingSolid() && tile->hasFlag(TILESTATE_BLOCKSOLID))) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHROOM, .puff = true };
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::checkRunePosition(const Position &position) const {
	const Position &casterPosition = m_player->getPosition();
	if (const auto floor = checkFloors(casterPosition, position)) {
		return Refusal { .message = floor, .puff = true };
	}

	const auto &tile = g_game().map.getTile(position);
	if (!tile) {
		g_logger().error("[Spell::playerRuneSpellCheck] - Invalid tile at position: {}, player: {}", position.toString(), m_player->getName());
		return Refusal { .message = RETURNVALUE_NOTPOSSIBLE, .puff = true };
	}
	const int32_t range = m_spell->getRange();
	if (range != -1 && !g_game().map.canThrowObjectTo(casterPosition, position, SightLine_CheckSightLineAndFloor, range, range)) {
		return Refusal { .message = RETURNVALUE_DESTINATIONOUTOFREACH, .puff = true };
	}
	if (const ReturnValue result = Combat::canDoCombat(m_player, tile, m_spell->getAggressive()); result != RETURNVALUE_NOERROR) {
		return Refusal { .message = result, .puff = true };
	}

	const auto &creature = tile->getBottomVisibleCreature(m_player);
	if ((m_spell->getBlockingCreature() && creature) || (m_spell->getBlockingSolid() && tile->hasFlag(TILESTATE_BLOCKSOLID) && !creature)) {
		return Refusal { .message = RETURNVALUE_NOTENOUGHROOM, .puff = true };
	}
	if (m_spell->getNeedTarget() && !creature) {
		return Refusal { .message = RETURNVALUE_CANONLYUSETHISRUNEONCREATURES, .puff = true };
	}
	if (m_spell->getAggressive() && m_spell->getNeedTarget() && creature) {
		return checkRuneTarget(creature);
	}
	return std::nullopt;
}

std::optional<SpellCast::Refusal> SpellCast::checkRuneTarget(const std::shared_ptr<Creature> &target) const {
	if (ExpertPvp::isEnabled() && Combat::isPlayerCombat(target)) {
		const auto relation = ExpertPvp::classifyRelation(m_player, target);
		const auto decision = ExpertPvp::evaluateCombatAction(ExpertPvpActionKind::RuneTarget, relation.facts);
		if (decision.handled && !decision.allowed) {
			const auto message = target->getPlayer() ? RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER : RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE;
			return Refusal { .message = message, .puff = true };
		}
		return std::nullopt;
	}

	const auto &targetPlayer = target->getPlayer();
	if (m_player->hasSecureMode() && targetPlayer && targetPlayer != m_player && m_player->getSkullClient(targetPlayer) == SKULL_NONE && !Combat::isInPvpZone(m_player, targetPlayer)) {
		return Refusal { .message = RETURNVALUE_TURNSECUREMODETOATTACKUNMARKEDPLAYERS, .puff = true };
	}
	return std::nullopt;
}

void SpellCast::lockProtectionZone(const std::shared_ptr<Creature> &target) const {
	if (!m_spell->getLockedPZ()) {
		return;
	}
	const auto worldType = g_game().getWorldType();
	if (worldType != WORLD_TYPE_PVP && worldType != WORLD_TYPE_PVP_ENFORCED) {
		return;
	}
	// With expert PvP the combat with a player decides it.
	if (ExpertPvp::isEnabled() && target && Combat::isPlayerCombat(target)) {
		return;
	}
	m_player->addInFightTicks(true);
	m_player->updateLastAggressiveAction();
}

void SpellCast::pay() const {
	if (m_spell->isSpender()) {
		spendHarmony();
	}
	if (m_spell->isBuilder()) {
		m_player->buildHarmony();
	}
	if (!m_player->hasFlag(PlayerFlags_t::HasNoExhaustion)) {
		m_spell->applyCooldowns(m_player);
	}
	if (m_spell->getAggressive()) {
		m_player->addInFightTicks();
		m_player->updateLastAggressiveAction();
	}
	if (m_spell->soundCastEffect != SoundEffect_t::SILENCE) {
		g_game().sendDoubleSoundEffect(m_player->getPosition(), m_spell->soundCastEffect, m_spell->soundImpactEffect, m_player);
	}
	// Only now, because what happened above can change the costs.
	payCosts(m_spell->getManaCost(m_player), m_spell->getSoulCost());
}

void SpellCast::spendHarmony() const {
	const uint8_t harmony = m_player->getHarmony();
	m_player->spendHarmony();
	// A time of 0 would end the cooldowns.
	if (harmony > 0) {
		m_player->clearCooldowns(false, true, 2000 * harmony);
	}

	constexpr auto sanctuarySubId = static_cast<uint32_t>(AttrSubId_t::Sanctuary);
	if (harmony == 0 || !m_player->wheel().getInstant(WheelInstant_t::SANCTUARY) || m_player->hasCondition(CONDITION_ATTRIBUTES, sanctuarySubId)) {
		return;
	}

	if (const auto &tile = m_player->getTile()) {
		const auto &item = Item::CreateItem(ITEM_SANCTUARY, 1);
		if (item && g_game().internalAddItem(tile, item, INDEX_WHEREEVER, FLAG_NOLIMIT) == RETURNVALUE_NOERROR) {
			item->startDecaying();
		}
	}

	const auto &condition = Condition::create(CONDITION_ATTRIBUTES, { .duration = 5000, .subId = sanctuarySubId });
	condition->setParameter(CONDITION_PARAM_BUFF_DAMAGEDEALT, 100 + 2 * harmony);
	condition->setParameter(CONDITION_PARAM_BUFF_HEALINGDEALT, 100 + 2 * harmony);
	m_player->addCondition(condition);
}

void SpellCast::payCosts(uint32_t mana, uint32_t soul) const {
	if (mana > 0) {
		m_player->addManaSpent(mana);
		m_player->changeMana(static_cast<int32_t>(0U - mana));
	}
	if (soul > 0 && !m_player->hasFlag(PlayerFlags_t::HasInfiniteSoul)) {
		m_player->changeSoul(static_cast<int32_t>(0U - soul));
	}
}
