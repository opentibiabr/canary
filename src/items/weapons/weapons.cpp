/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/weapons/weapons.hpp"

#include "creatures/players/components/weapon_proficiency.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/items.hpp"
#include "items/weapons/weapon_attack.hpp"
#include "items/weapons/weapon_formulas.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/global/lua_variant.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <optional>
	#include <utility>

	#include <fmt/format.h>
#endif

namespace {
	/// The costs are paid with signed numbers, so a percent without sense costs the largest one, which nobody has.
	int32_t getPercentCost(int64_t maximum, uint32_t percent) {
		return static_cast<int32_t>(std::min<int64_t>(maximum * percent / 100, std::numeric_limits<int32_t>::max()));
	}

	/// What the attack hits, for the script: the id of the creature, or the place where a shot that missed lands.
	struct AttackVariant {
		const LuaVariant &variant;

		void push(lua_State* L) const {
			Lua::pushVariant(L, variant);
		}
	};

	/// The bow or the crossbow of an item that is ammunition. The item in the hand is only looked up for those.
	std::shared_ptr<Item> findBow(const Player &player, const std::shared_ptr<Item> &item) {
		return item && item->getWeaponType() == WEAPON_AMMO ? player.getWeapon(true) : nullptr;
	}

	double getProficiencyAttack(const Player &player) {
		return player.weaponProficiency().getStat(WeaponProficiencyBonus_t::ATTACK_DAMAGE);
	}

	WeaponFormulas::AttackerPower getMeleePower(const Player &player, const std::shared_ptr<Item> &item) {
		return { .level = player.getLevel(), .skill = player.getWeaponSkill(item), .attackFactor = player.getAttackFactor() };
	}

	WeaponFormulas::AttackerPower getDistancePower(const Player &player) {
		return { .level = player.getLevel(), .skill = player.getSkillLevel(SKILL_DISTANCE), .attackFactor = player.getAttackFactor() };
	}

	/// For a shot of ammunition. The bow gives the range, and its own requirements count too.
	int32_t getPercentWithBow(const Weapon &ammunition, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &bow) {
		const int32_t range = (bow ? bow : item)->getShootRange();
		int32_t bowPercent = 100;
		if (const auto bowWeapon = g_weapons().getWeapon(bow)) {
			bowPercent = bowWeapon->getDamagePercent(player, target, range);
			if (bowPercent == 0) {
				return 0;
			}
		}
		return bowPercent * ammunition.getDamagePercent(player, target, range) / 100;
	}

	WeaponFormulas::ShotTarget classifyTarget(const std::shared_ptr<Creature> &target) {
		if (!target) {
			return WeaponFormulas::ShotTarget::Nobody;
		}
		return target->getPlayer() ? WeaponFormulas::ShotTarget::Player : WeaponFormulas::ShotTarget::Other;
	}

	int32_t drawDamage(const WeaponFormulas::DamageLimits &limits) {
		return -normal_random(limits.least, limits.most);
	}
}

// Weapons

Weapons &Weapons::getInstance() {
	return inject<Weapons>();
}

WeaponShared_ptr Weapons::getWeapon(const std::shared_ptr<Item> &item) const {
	if (!item) {
		return nullptr;
	}
	const auto found = m_weapons.find(item->getID());
	return found != m_weapons.end() ? found->second : nullptr;
}

int32_t Weapons::getMaxMeleeDamage(int32_t attackSkill, int32_t attackValue) {
	return WeaponFormulas::getMaxMonsterMeleeDamage(attackSkill, attackValue);
}

bool Weapons::registerLuaEvent(const WeaponShared_ptr &weapon, bool fromXML /* = false */) {
	// An id that no item has gives the first type, and the weapon then becomes the one of that type.
	auto &itemType = Item::items.getItemType(weapon->getID());
	weapon->applyRequirements(itemType);
	weapon->configureWeapon(itemType);
	if (fromXML) {
		weapon->setFromXML(true);
	}
	m_weapons.insert_or_assign(weapon->getID(), weapon);
	return true;
}

void Weapons::clear(bool onlyFromXML /* = false */) {
	if (!onlyFromXML) {
		m_weapons.clear();
		return;
	}

	const auto removed = std::erase_if(m_weapons, [](const auto &entry) {
		if (!entry.second->isFromXML()) {
			return false;
		}
		g_logger().debug("Weapon with id '{}' is from XML and will be removed.", entry.first);
		return true;
	});
	if (removed > 0) {
		g_logger().debug("Removed '{}' Weapon from XML.", removed);
	}
}

void Weapons::restoreLuaWeapons(Items &items) const {
	for (const auto &[id, weapon] : m_weapons) {
		if (weapon->isFromXML() || id >= items.size()) {
			continue;
		}
		if (auto &itemType = items.getItemType(id); itemType.id == id) {
			weapon->applyRequirements(itemType);
		}
	}
}

// Weapon

void Weapon::applyRequirements(ItemType &itemType) const {
	itemType.weaponType = m_weaponType;
	if (m_requirements.wieldInfo == WIELDINFO_NONE) {
		return;
	}
	itemType.wieldInfo = m_requirements.wieldInfo;
	itemType.vocationString = m_requirements.vocationNames;
	itemType.minReqLevel = m_requirements.level;
	itemType.minReqMagicLevel = m_requirements.magicLevel;
}

void Weapon::configureWeapon(ItemType &itemType) {
	m_id = itemType.id;
}

void Weapon::loadElement(const ItemType &itemType) {
	if (!itemType.abilities) {
		m_element = {};
		return;
	}
	m_element = { .type = itemType.abilities->elementType, .damage = itemType.abilities->elementDamage };
	m_params.aggressive = true;
	m_params.useCharges = true;
}

void Weapon::addVocWeaponMap(const std::string &vocationName) {
	m_requirements.vocations.push_back(g_vocations().getVocationId(vocationName));
}

bool Weapon::useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const {
	const int32_t percent = getDamagePercent(player, target, item->getShootRange());
	if (percent == 0) {
		return false;
	}
	WeaponAttack(*this, player, item, target, percent).hit();
	return true;
}

bool Weapon::useFist(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target) {
	if (Position::getDiagonalDistance(player->getPosition(), target->getPosition()) > 1) {
		return false;
	}

	static const CombatParams params = [] {
		CombatParams fist;
		fist.combatType = COMBAT_PHYSICALDAMAGE;
		fist.blockedByArmor = true;
		fist.blockedByShield = true;
		fist.soundImpactEffect = SoundEffect_t::HUMAN_CLOSE_ATK_FIST;
		return fist;
	}();
	constexpr int32_t fistAttack = 7;

	CombatDamage damage;
	damage.origin = player->getPlayerVocationEnum() == VOCATION_MONK_CIP ? ORIGIN_FIST : ORIGIN_MELEE;
	damage.primary.type = params.combatType;
	damage.primary.value = drawDamage({ .least = 0, .most = WeaponFormulas::getMaxMeleeDamage(getMeleePower(*player, nullptr), fistAttack) });
	Combat::doCombatHealth(player, target, damage, params);

	if (!player->hasFlag(PlayerFlags_t::NotGainSkill) && player->getAddAttackSkill()) {
		player->addSkillAdvance(SKILL_FIST, 1);
	}
	return true;
}

bool Weapon::calculateSkillFormula(const std::shared_ptr<Player> &player, int32_t &attackSkill, int32_t &attackValue, float &attackFactor, int16_t &elementAttack, CombatDamage &damage, bool useCharges /* = false */) const {
	const auto tool = player->getWeapon();
	if (!tool) {
		return false;
	}

	attackValue = static_cast<int32_t>(tool->getAttack() + getProficiencyAttack(*player));
	const auto bow = findBow(*player, tool);
	if (bow) {
		attackValue += bow->getAttack();
	}

	damage.secondary.type = getElementType();
	const bool hasElement = damage.secondary.type != COMBAT_NONE;
	if (hasElement) {
		elementAttack = getElementDamageValue();
		attackValue += elementAttack;
	}

	if (useCharges) {
		if (const uint16_t charges = tool->getCharges(); charges != 0) {
			g_game().transformItem(tool, tool->getID(), charges - 1);
		}
	}

	attackSkill = player->getWeaponSkill(bow ? bow : tool);
	attackFactor = player->getAttackFactor();
	return hasElement;
}

int32_t Weapon::getDamagePercent(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, int32_t shootRange) const {
	const auto &playerPosition = player->getPosition();
	const auto &targetPosition = target->getPosition();
	if (playerPosition.z != targetPosition.z) {
		return 0;
	}
	const auto range = static_cast<int32_t>(shootRange + player->weaponProficiency().getStat(WeaponProficiencyBonus_t::ATTACK_RANGE));
	if (Position::getDiagonalDistance(playerPosition, targetPosition) > range) {
		return 0;
	}

	if (player->hasFlag(PlayerFlags_t::IgnoreWeaponCheck)) {
		return 100;
	}

	if (player->getMana() < getManaCost(player) || player->getHealth() < getHealthCost(player) || player->getSoul() < m_costs.soul) {
		return 0;
	}
	if (m_requirements.premium && !player->isPremium()) {
		return 0;
	}
	const auto &vocations = m_requirements.vocations;
	if (!vocations.empty() && std::ranges::find(vocations, player->getVocationId()) == vocations.end()) {
		return 0;
	}

	const bool isLevelTooLow = player->getLevel() < m_requirements.level;
	const bool isMagicLevelTooLow = player->getMagicLevel() < m_requirements.magicLevel;
	if (!isLevelTooLow && !isMagicLevelTooLow) {
		return 100;
	}
	if (!m_requirements.allowsLowLevel) {
		return 0;
	}
	return isLevelTooLow && isMagicLevelTooLow ? 25 : 50;
}

uint32_t Weapon::getManaCost(const std::shared_ptr<Player> &player) const {
	if (m_costs.mana != 0 || m_costs.manaPercent == 0) {
		return m_costs.mana;
	}
	return static_cast<uint32_t>(getPercentCost(player->getMaxMana(), m_costs.manaPercent));
}

int32_t Weapon::getHealthCost(const std::shared_ptr<Player> &player) const {
	if (m_costs.health != 0 || m_costs.healthPercent == 0) {
		return m_costs.health;
	}
	return getPercentCost(player->getMaxHealth(), m_costs.healthPercent);
}

std::shared_ptr<Combat> Weapon::getCombat() {
	if (!m_combat) {
		m_combat = std::make_shared<Combat>();
	}
	return m_combat;
}

void Weapon::enableChain() {
	m_params.chainCallback = std::make_unique<ChainCallback>();
}

void Weapon::executeChain(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target) const {
	if (m_combat) {
		m_combat->doCombatChain(player, target, m_params.aggressive);
		g_logger().debug("Weapon::internalUseWeapon - Chain callback executed.");
	}
}

void Weapon::executeUseWeapon(const std::shared_ptr<Player> &player, const LuaVariant &target) const {
	const auto describe = [this, &player] {
		return fmt::format("[Weapon::executeUseWeapon - Player {} weaponId {}]", player->getName(), m_id);
	};
	m_function.call(describe, player, AttackVariant { target });
}

// WeaponMelee

WeaponMelee::WeaponMelee() {
	auto &params = editParams();
	params.combatType = COMBAT_PHYSICALDAMAGE;
	params.blockedByArmor = true;
	params.blockedByShield = true;
}

void WeaponMelee::configureWeapon(ItemType &itemType) {
	loadElement(itemType);
	Weapon::configureWeapon(itemType);
}

bool WeaponMelee::useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const {
	const int32_t percent = getDamagePercent(player, target, item->getShootRange());
	if (percent == 0) {
		return false;
	}
	const WeaponAttack attack(*this, player, item, target, percent);
	attack.cleave();
	attack.hit();
	return true;
}

int32_t WeaponMelee::getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &, const std::shared_ptr<Item> &item, bool maxDamage /* = false */) const {
	const auto limits = WeaponFormulas::getMeleeLimits(
		getMeleePower(*player, item), item->getAttack(), getElementDamageValue(), getProficiencyAttack(*player), player->getVocation()->getFactors().meleeDamage
	);
	return maxDamage ? -limits.most : drawDamage(limits);
}

int32_t WeaponMelee::getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &, const std::shared_ptr<Item> &item) const {
	if (getElementType() == COMBAT_NONE) {
		return 0;
	}
	return drawDamage(WeaponFormulas::getMeleeElementLimits(getMeleePower(*player, item), getElement().damage, player->getVocation()->getFactors().meleeDamage));
}

std::optional<WeaponSkillAdvance> WeaponMelee::getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) const {
	WeaponSkillAdvance advance;
	switch (item->getWeaponType()) {
		case WEAPON_FIST:
			advance.skill = SKILL_FIST;
			break;
		case WEAPON_SWORD:
			advance.skill = SKILL_SWORD;
			break;
		case WEAPON_CLUB:
			advance.skill = SKILL_CLUB;
			break;
		case WEAPON_AXE:
			advance.skill = SKILL_AXE;
			break;
		default:
			return std::nullopt;
	}
	advance.tries = player->getAddAttackSkill() && player->getLastAttackBlockType() != BLOCK_IMMUNITY ? 1 : 0;
	return advance;
}

// WeaponDistance

WeaponDistance::WeaponDistance() {
	auto &params = editParams();
	params.combatType = COMBAT_PHYSICALDAMAGE;
	params.blockedByArmor = true;
}

void WeaponDistance::configureWeapon(ItemType &itemType) {
	editParams().distanceEffect = itemType.shootType;
	loadElement(itemType);
	Weapon::configureWeapon(itemType);
}

bool WeaponDistance::useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const {
	const bool isAmmunition = Item::items[getID()].weaponType == WEAPON_AMMO;
	auto bow = isAmmunition || item->getWeaponType() == WEAPON_AMMO ? player->getWeapon(true) : nullptr;
	const int32_t percent = isAmmunition ? getPercentWithBow(*this, player, item, target, bow) : getDamagePercent(player, target, item->getShootRange());
	if (percent == 0) {
		return false;
	}

	const WeaponAttack attack(*this, player, item, target, percent, std::move(bow));
	if (attack.drawHit()) {
		attack.hit();
	} else {
		attack.miss();
	}
	return true;
}

int32_t WeaponDistance::getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item, bool maxDamage /* = false */) const {
	auto attack = static_cast<int32_t>(item->getAttack() + getProficiencyAttack(*player));
	bool hasElement = false;
	if (const auto bow = findBow(*player, item)) {
		// The element of the ammunition makes its whole damage bigger, and then each part gets smaller below.
		const auto &abilities = Item::items[item->getID()].abilities;
		if (abilities && abilities->elementDamage != 0) {
			attack += abilities->elementDamage;
			hasElement = true;
		}
		attack += bow->getAttack();
	}

	const auto power = getDistancePower(*player);
	if (maxDamage) {
		return -WeaponFormulas::getMaxDistanceDamage(power, attack);
	}
	return drawDamage(WeaponFormulas::getDistanceLimits(power, attack, hasElement, classifyTarget(target), player->getVocation()->getFactors().distanceDamage));
}

int32_t WeaponDistance::getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item) const {
	if (getElementType() == COMBAT_NONE) {
		return 0;
	}

	int32_t attack = getElement().damage;
	if (const auto bow = findBow(*player, item)) {
		attack += item->getAttack() + bow->getAttack();
	}
	return drawDamage(WeaponFormulas::getDistanceElementLimits(getDistancePower(*player), attack, classifyTarget(target), player->getVocation()->getFactors().distanceDamage));
}

std::optional<WeaponSkillAdvance> WeaponDistance::getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &) const {
	WeaponSkillAdvance advance { .skill = SKILL_DISTANCE };
	if (player->getAddAttackSkill()) {
		const auto blockType = player->getLastAttackBlockType();
		if (blockType == BLOCK_NONE) {
			advance.tries = 2;
		} else if (blockType == BLOCK_DEFENSE || blockType == BLOCK_ARMOR) {
			advance.tries = 1;
		}
	}
	return advance;
}

// WeaponWand

void WeaponWand::configureWeapon(ItemType &itemType) {
	editParams().distanceEffect = itemType.shootType;
	// The client shows these two as the damage of the wand.
	itemType.combatType = getCombatType();
	itemType.maxHitChance = (m_minDamage + m_maxDamage) / 2;
	Weapon::configureWeapon(itemType);
}

int32_t WeaponWand::getWeaponDamage(const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, const std::shared_ptr<Item> &, bool maxDamage /* = false */) const {
	return maxDamage ? -m_maxDamage : drawDamage({ .least = m_minDamage, .most = m_maxDamage });
}

int32_t WeaponWand::getElementDamage(const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &, const std::shared_ptr<Item> &) const {
	return 0;
}

std::optional<WeaponSkillAdvance> WeaponWand::getSkillAdvance(const std::shared_ptr<Player> &, const std::shared_ptr<Item> &) const {
	return std::nullopt;
}
