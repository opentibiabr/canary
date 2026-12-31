/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/weapons/weapon_attack.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/players/components/weapon_proficiency.hpp"
#include "creatures/players/components/weapon_proficiency_augments.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "items/weapons/weapon_formulas.hpp"
#include "items/weapons/weapons.hpp"
#include "lua/global/lua_variant.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <string_view>
	#include <utility>
#endif

namespace {
	/// The tiles at the two sides of the target, seen from the player.
	std::array<std::shared_ptr<Tile>, 2> getSideTiles(const Position &player, const Position &target) {
		auto first = target;
		auto second = target;
		if (player.x == target.x) {
			++first.x;
			--second.x;
		} else if (player.y == target.y) {
			++first.y;
			--second.y;
		} else {
			first.x += player.x < target.x ? -1 : 1;
			second.y += player.y < target.y ? -1 : 1;
		}
		return { g_game().map.getTile(first), g_game().map.getTile(second) };
	}

	/// These give back the mana that they take, when the server is configured for it.
	bool isBeginningWand(std::string_view name) {
		return name == "wand of vortex" || name == "snakebite rod";
	}

	bool isBeginningAmmunition(std::string_view name) {
		return name == "arrow" || name == "bolt" || name == "spear";
	}
}

WeaponAttack::WeaponAttack(const Weapon &weapon, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) :
	m_weapon(weapon), m_player(player), m_item(item), m_target(target) { }

bool WeaponAttack::check() {
	m_damagePercent = m_weapon.getDamagePercent(m_player, m_target, m_item->getShootRange());
	return m_damagePercent != 0;
}

bool WeaponAttack::checkWithBow() {
	const bool isAmmunition = Item::items[m_weapon.getID()].weaponType == WEAPON_AMMO;
	if (isAmmunition || m_item->getWeaponType() == WEAPON_AMMO) {
		m_bow = m_player->getWeapon(true);
	}
	if (!isAmmunition) {
		return check();
	}

	const int32_t range = (m_bow ? m_bow : m_item)->getShootRange();
	int32_t bowPercent = 100;
	if (const auto bowWeapon = g_weapons().getWeapon(m_bow)) {
		bowPercent = bowWeapon->getDamagePercent(m_player, m_target, range);
		if (bowPercent == 0) {
			return false;
		}
	}
	m_damagePercent = bowPercent * m_weapon.getDamagePercent(m_player, m_target, range) / 100;
	return m_damagePercent != 0;
}

bool WeaponAttack::drawHit() const {
	const int32_t chance = getHitChance();
	return chance >= uniform_random(1, 100);
}

int32_t WeaponAttack::getHitChance() const {
	if (hasPerfectShot()) {
		return 100;
	}

	const ItemType &itemType = Item::items[m_weapon.getID()];
	int32_t chance = itemType.hitChance;
	if (chance == 0) {
		int32_t maxHitChance = itemType.maxHitChance;
		if (maxHitChance == -1) {
			maxHitChance = itemType.ammoType != AMMO_NONE ? 90 : 75;
		}
		const auto distance = Position::getDiagonalDistance(m_target->getPosition(), m_player->getPosition());
		chance = WeaponFormulas::getHitChance(m_player->getSkillLevel(SKILL_DISTANCE), distance, maxHitChance);
	}

	if (m_bow && m_item->getWeaponType() == WEAPON_AMMO) {
		if (const int32_t bowChance = m_bow->getHitChance(); bowChance != 0) {
			chance += bowChance + WeaponProficiencyAugments::scaleFractionToPercentagePoints(m_player->weaponProficiency().getStat(WeaponProficiencyBonus_t::RANGED_HIT_CHANCE));
		}
	}
	return chance;
}

bool WeaponAttack::hasPerfectShot() const {
	const auto distanceX = Position::getDistanceX(m_target->getPosition(), m_player->getPosition());
	const auto distanceY = Position::getDistanceY(m_target->getPosition(), m_player->getPosition());
	int32_t damageX = m_player->getPerfectShotDamage(static_cast<uint8_t>(distanceX));
	int32_t damageY = m_player->getPerfectShotDamage(static_cast<uint8_t>(distanceY));

	// This type does not use the bonus of the other hand. What is thrown has the type missile, so it does.
	if (Item::items[m_weapon.getID()].weaponType == WEAPON_DISTANCE) {
		const auto otherItem = m_player->getInventoryItem(CONST_SLOT_RIGHT);
		if (otherItem && otherItem->getWeaponType() != WEAPON_NONE) {
			if (const auto &abilities = Item::items[otherItem->getID()].abilities) {
				if (abilities->perfectShotRange == distanceX) {
					damageX -= abilities->perfectShotDamage;
				} else if (abilities->perfectShotRange == distanceY) {
					damageY -= abilities->perfectShotDamage;
				}
			}
		}
	}
	return damageX != 0 || damageY != 0;
}

void WeaponAttack::hit() const {
	strike(m_target, 0);
}

void WeaponAttack::cleave() const {
	// This takes a charge of the items that give the bonus, also when there is nobody at the sides.
	const int32_t percent = m_player->getCleavePercent(true);
	const auto &playerPosition = m_player->getPosition();
	const auto &targetPosition = m_target->getPosition();
	if (percent <= 0 || playerPosition == targetPosition) {
		return;
	}

	for (const auto &tile : getSideTiles(playerPosition, targetPosition)) {
		if (tile) {
			strikeCreaturesOn(tile, percent);
		}
	}
}

void WeaponAttack::strikeCreaturesOn(const std::shared_ptr<Tile> &tile, int32_t cleavePercent) const {
	const auto* creaturesOfTile = tile->getCreatures();
	if (!creaturesOfTile || creaturesOfTile->empty()) {
		return;
	}

	// A script of a hit can remove or move any creature, and that changes the list of the tile.
	const CreatureVector creatures = *creaturesOfTile;
	for (const auto &creature : creatures) {
		if (creature->isRemoved() || creature->getTile() != tile) {
			continue;
		}
		if (creature->getMonster() || (creature->getPlayer() && !m_player->hasSecureMode())) {
			strike(creature, cleavePercent);
		}
	}
}

void WeaponAttack::strike(const std::shared_ptr<Creature> &creature, int32_t cleavePercent) const {
	sendAttackSound();

	if (m_weapon.isScripted()) {
		// The script decides who is hit, so there is no second call for the ones at the sides, and nothing to pay for them.
		if (cleavePercent != 0) {
			return;
		}
		LuaVariant variant;
		variant.type = VARIANT_NUMBER;
		variant.number = creature->getID();
		m_weapon.executeUseWeapon(m_player, variant);
	} else {
		// The chain does not use this damage, but it is drawn first, so the random numbers after it do not depend on the configuration.
		auto damage = drawDamage(creature, cleavePercent);
		if (m_weapon.hasChain() && g_configManager().getBoolean(TOGGLE_CHAIN_SYSTEM)) {
			m_weapon.executeChain(m_player, creature);
		} else {
			Combat::doCombatHealth(m_player, creature, damage, m_weapon.getParams());
		}
	}

	pay(creature->getTile());
}

CombatDamage WeaponAttack::drawDamage(const std::shared_ptr<Creature> &creature, int32_t cleavePercent) const {
	CombatDamage damage;
	switch (m_item->getWeaponType()) {
		case WEAPON_AMMO:
		case WEAPON_DISTANCE:
		case WEAPON_MISSILE:
			damage.origin = ORIGIN_RANGED;
			break;
		case WEAPON_FIST:
			damage.origin = ORIGIN_FIST;
			break;
		default:
			damage.origin = ORIGIN_MELEE;
			break;
	}

	const int32_t total = m_weapon.getWeaponDamage(m_player, creature, m_item) * m_damagePercent / 100;
	const auto shares = WeaponFormulas::splitDamage(total, m_item->getAttack(), m_weapon.getElementDamageValue());
	damage.primary.type = m_weapon.getCombatType();
	damage.primary.value = shares.physical;
	damage.secondary.type = m_weapon.getElementType();
	damage.secondary.value = shares.element;

	if (cleavePercent != 0) {
		damage.extension = true;
		damage.exString = "cleave damage";
		damage.primary.value = damage.primary.value * cleavePercent / 100;
		damage.secondary.value = damage.secondary.value * cleavePercent / 100;
	}
	return damage;
}

void WeaponAttack::sendAttackSound() const {
	const auto &params = m_weapon.getParams();
	if (params.soundCastEffect == SoundEffect_t::SILENCE) {
		g_game().sendDoubleSoundEffect(m_player->getPosition(), m_player->getHitSoundEffect(), m_player->getAttackSoundEffect(), m_player);
	} else {
		g_game().sendDoubleSoundEffect(m_player->getPosition(), params.soundCastEffect, params.soundImpactEffect, m_player);
	}
}

void WeaponAttack::miss() const {
	const auto tile = drawLandingTile();
	if (m_weapon.isScripted()) {
		LuaVariant variant;
		variant.type = VARIANT_TARGETPOSITION;
		variant.pos = tile ? tile->getPosition() : m_target->getPosition();
		m_weapon.executeUseWeapon(m_player, variant);
	} else if (tile) {
		const auto &position = tile->getPosition();
		Combat::postCombatEffects(m_player, m_player->getPosition(), position, m_weapon.getParams());
		g_game().addMagicEffect(position, CONST_ME_POFF);
		g_game().sendSingleSoundEffect(position, SoundEffect_t::PHYSICAL_RANGE_MISS, m_player);
	}
	pay(tile);
}

std::shared_ptr<Tile> WeaponAttack::drawLandingTile() const {
	const auto &targetPosition = m_target->getPosition();
	if (Position::areInRange<1, 1, 0>(m_player->getPosition(), targetPosition)) {
		return m_target->getTile();
	}

	// Each miss shuffles the order that the miss before it left.
	static std::array<std::pair<int8_t, int8_t>, 9> offsets { { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 0, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } } };
	std::shuffle(offsets.begin(), offsets.end(), getRandomGenerator());
	for (const auto &[offsetX, offsetY] : offsets) {
		const auto tile = g_game().map.getTile(targetPosition.x + offsetX, targetPosition.y + offsetY, targetPosition.z);
		if (tile && !tile->hasFlag(TILESTATE_IMMOVABLEBLOCKSOLID) && tile->getGround()) {
			return tile;
		}
	}
	return m_target->getTile();
}

void WeaponAttack::pay(const std::shared_ptr<Tile> &landingTile) const {
	advanceSkill();
	payPlayerCosts();
	useUpItem(landingTile);
}

void WeaponAttack::advanceSkill() const {
	if (m_player->hasFlag(PlayerFlags_t::NotGainSkill)) {
		return;
	}
	if (const auto advance = m_weapon.getSkillAdvance(m_player, m_item)) {
		m_player->addSkillAdvance(advance->skill, advance->tries);
	}
}

void WeaponAttack::payPlayerCosts() const {
	if (const uint32_t mana = m_weapon.getManaCost(m_player); mana != 0) {
		m_player->addManaSpent(mana);
		m_player->changeMana(-static_cast<int32_t>(mana));
		if (g_configManager().getBoolean(REFUND_BEGINNING_WEAPON_MANA) && isBeginningWand(m_item->getName())) {
			m_player->changeMana(static_cast<int32_t>(mana));
		}
	}
	if (const int32_t health = m_weapon.getHealthCost(m_player); health != 0) {
		m_player->changeHealth(-health);
	}
	if (const uint32_t soul = m_weapon.getCosts().soul; soul != 0 && !m_player->hasFlag(PlayerFlags_t::HasInfiniteSoul)) {
		m_player->changeSoul(-static_cast<int32_t>(soul));
	}
}

void WeaponAttack::useUpItem(const std::shared_ptr<Tile> &landingTile) const {
	const auto &costs = m_weapon.getCosts();
	const bool isKept = !g_configManager().getBoolean(REMOVE_BEGINNING_WEAPON_AMMO) && isBeginningAmmunition(m_item->getName());

	if (!isKept && costs.breakChance != 0 && uniform_random(1, 100) <= costs.breakChance) {
		removeOne();
		return;
	}

	switch (costs.action) {
		case WEAPONACTION_REMOVECOUNT:
			if (!isKept && g_configManager().getBoolean(REMOVE_WEAPON_AMMO)) {
				removeOne();
			}
			break;
		case WEAPONACTION_REMOVECHARGE:
			if (const uint16_t charges = m_item->getCharges(); charges != 0 && g_configManager().getBoolean(REMOVE_WEAPON_CHARGES)) {
				g_game().transformItem(m_item, m_item->getID(), charges - 1);
			}
			break;
		case WEAPONACTION_MOVE:
			g_game().internalMoveItem(m_item->getParent(), landingTile, INDEX_WHEREEVER, m_item, 1, nullptr, FLAG_NOLIMIT);
			break;
		case WEAPONACTION_NONE:
			break;
	}
}

void WeaponAttack::removeOne() const {
	if (const uint16_t count = m_item->getItemCount(); count > 1) {
		g_game().transformItem(m_item, m_item->getID(), count - 1);
	} else {
		g_game().internalRemoveItem(m_item);
	}
	m_player->updateSupplyTracker(m_item);
}
