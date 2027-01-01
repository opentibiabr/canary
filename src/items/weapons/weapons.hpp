/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/combat/combat.hpp"
#include "creatures/creatures_definitions.hpp"
#include "lua/scripts/script_function.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <optional>
	#include <string>
	#include <string_view>
	#include <vector>
#endif

class Weapon;
class Player;
class Creature;
class Item;
class ItemType;
class Items;

struct LuaVariant;

using WeaponShared_ptr = std::shared_ptr<Weapon>;

/// The weapons of items.xml and of the scripts, by the id of their item.
class Weapons {
public:
	Weapons() = default;
	~Weapons() = default;

	// non-copyable
	Weapons(const Weapons &) = delete;
	Weapons &operator=(const Weapons &) = delete;

	static Weapons &getInstance();

	/// The answer owns the weapon, because a script can reload the scripts in the middle of an attack.
	WeaponShared_ptr getWeapon(const std::shared_ptr<Item> &item) const;

	static int32_t getMaxMeleeDamage(int32_t attackSkill, int32_t attackValue);

	/// The only way in for both sources. It writes what the weapon asks for in the type of its item, reads from there what the attack
	/// needs, and takes the place of another weapon with the same id. It is always true.
	bool registerLuaEvent(const WeaponShared_ptr &weapon, bool fromXML = false);
	void clear(bool onlyFromXML = false);
	/// For new item types, which do not know the weapons of the scripts yet.
	void restoreLuaWeapons(Items &items) const;

private:
	std::map<uint32_t, WeaponShared_ptr> m_weapons;
};

constexpr auto g_weapons = Weapons::getInstance;

/// What a player needs for the whole damage of a weapon.
struct WeaponRequirements {
	uint32_t level = 0;
	uint32_t magicLevel = 0;
	/// Without any vocation here, all of them can use the weapon.
	std::vector<uint16_t> vocations;
	bool premium = false;
	/// A level that is too low takes half of the damage, and so does a magic level, instead of refusing the attack.
	bool allowsLowLevel = false;

	/// Only for the description of the item: flags of WieldInfo_t, and the names of the vocations.
	uint32_t wieldInfo = WIELDINFO_NONE;
	std::string vocationNames;
};

/// What each attack takes from the player and from the item. A percent counts only when its fixed cost is zero.
struct WeaponCosts {
	uint32_t mana = 0;
	uint32_t manaPercent = 0;
	int32_t health = 0;
	uint32_t healthPercent = 0;
	uint32_t soul = 0;
	uint8_t breakChance = 0;
	WeaponAction_t action = WEAPONACTION_NONE;
};

/// The second damage of a weapon, beside the one of its combat type.
struct WeaponElement {
	CombatType_t type = COMBAT_NONE;
	uint16_t damage = 0;
};

/// What an attack trains. The player receives it also with zero tries.
struct WeaponSkillAdvance {
	skills_t skill = SKILL_NONE;
	uint32_t tries = 0;
};

/// The rules of one kind of item as a weapon. It does not change during an attack, and WeaponAttack has the steps of one.
class Weapon {
public:
	Weapon() = default;
	virtual ~Weapon() = default;

	// non-copyable
	Weapon(const Weapon &) = delete;
	Weapon &operator=(const Weapon &) = delete;

	void applyRequirements(ItemType &itemType) const;
	virtual void configureWeapon(ItemType &itemType);

	/// If the player has to wait for the next action before the attack.
	[[nodiscard]] virtual bool interruptSwing() const {
		return false;
	}

	/// False when the player could not attack. A shot that misses is true.
	virtual bool useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const;
	static bool useFist(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target);

	/// The damages are negative, and a new one is drawn each time. The combat of the spells asks for them too, also without a target.
	[[nodiscard]] virtual int32_t getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item, bool maxDamage = false) const = 0;
	[[nodiscard]] virtual int32_t getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item) const = 0;
	[[nodiscard]] virtual CombatType_t getElementType() const {
		return m_element.type;
	}
	[[nodiscard]] int16_t getElementDamageValue() const {
		return static_cast<int16_t>(m_element.damage);
	}

	/// Fills the values for the formula of a spell with the weapon that the player holds now. True when it has an element.
	bool calculateSkillFormula(const std::shared_ptr<Player> &player, int32_t &attackSkill, int32_t &attackValue, float &attackFactor, int16_t &elementAttack, CombatDamage &damage, bool useCharges = false) const;

	/// How much of the damage the player can do from where he is, in percent. With zero he cannot attack.
	[[nodiscard]] int32_t getDamagePercent(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, int32_t shootRange) const;
	[[nodiscard]] uint32_t getManaCost(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] int32_t getHealthCost(const std::shared_ptr<Player> &player) const;
	/// Nothing when the weapon trains no skill.
	[[nodiscard]] virtual std::optional<WeaponSkillAdvance> getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) const = 0;

	[[nodiscard]] const WeaponCosts &getCosts() const {
		return m_costs;
	}
	[[nodiscard]] const CombatParams &getParams() const {
		return m_params;
	}

	uint16_t getID() const {
		return m_id;
	}
	void setID(uint16_t id) {
		m_id = id;
	}

	WeaponType_t getWeaponType() const {
		return m_weaponType;
	}
	void setWeaponType(WeaponType_t weaponType) {
		m_weaponType = weaponType;
	}

	/// The type of the main damage.
	CombatType_t getCombatType() const {
		return m_params.combatType;
	}
	void setCombatType(CombatType_t combatType) {
		m_params.combatType = combatType;
	}

	void setRequiredLevel(uint32_t level) {
		m_requirements.level = level;
	}
	void setRequiredMagLevel(uint32_t magicLevel) {
		m_requirements.magicLevel = magicLevel;
	}
	void setNeedPremium(bool premium) {
		m_requirements.premium = premium;
	}
	void setWieldUnproperly(bool unproperly) {
		m_requirements.allowsLowLevel = unproperly;
	}
	/// A name that no vocation has counts as VOCATION_NONE, so a weapon with only wrong names refuses every other vocation.
	void addVocWeaponMap(const std::string &vocationName);

	/// Adds the flags to the ones that are there.
	void setWieldInfo(uint32_t info) {
		m_requirements.wieldInfo |= info;
	}
	const std::string &getVocationString() const {
		return m_requirements.vocationNames;
	}
	void setVocationString(std::string_view names) {
		m_requirements.vocationNames = names;
	}

	void setMana(uint32_t mana) {
		m_costs.mana = mana;
	}
	void setManaPercent(uint32_t percent) {
		m_costs.manaPercent = percent;
	}
	void setHealth(int32_t health) {
		m_costs.health = health;
	}
	void setHealthPercent(uint32_t percent) {
		m_costs.healthPercent = percent;
	}
	void setSoul(uint32_t soul) {
		m_costs.soul = soul;
	}
	void setBreakChance(uint8_t percent) {
		m_costs.breakChance = percent;
	}
	void setAction(WeaponAction_t action) {
		m_costs.action = action;
	}

	bool isFromXML() const {
		return m_fromXML;
	}
	void setFromXML(bool fromXML) {
		m_fromXML = fromXML;
	}

	double getChainSkillValue() const {
		return m_chainSkillValue;
	}
	void setChainSkillValue(double value) {
		m_chainSkillValue = value;
	}
	bool isChainDisabled() const {
		return m_isChainDisabled;
	}
	void setDisabledChain() {
		m_isChainDisabled = true;
	}

	/// The combat of the chain, created by the first call. Only the weapons of items.xml have one.
	std::shared_ptr<Combat> getCombat();
	/// From now on an attack is a chain of the combat, while the server has the chain system on.
	void enableChain();
	[[nodiscard]] bool hasChain() const {
		return m_params.chainCallback != nullptr;
	}
	void executeChain(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target) const;

	/// Takes the function on the top of the Lua stack. With any other value there the weapon is still scripted: each attack reports an
	/// error and does no damage.
	bool loadFunction() {
		m_isScripted = true;
		return m_function.bindFromStack("Weapon");
	}
	/// If the script takes the place of the damage. The costs do not depend on it, nor on its answer.
	[[nodiscard]] bool isScripted() const {
		return m_isScripted;
	}
	void executeUseWeapon(const std::shared_ptr<Player> &player, const LuaVariant &target) const;

protected:
	/// For the families whose element comes from the item.
	void loadElement(const ItemType &itemType);
	[[nodiscard]] const WeaponElement &getElement() const {
		return m_element;
	}

	/// To fill them in the constructor and in configureWeapon.
	[[nodiscard]] CombatParams &editParams() {
		return m_params;
	}

private:
	CombatParams m_params;
	WeaponRequirements m_requirements;
	WeaponCosts m_costs;
	WeaponElement m_element;
	ScriptFunction m_function;
	std::shared_ptr<Combat> m_combat;
	double m_chainSkillValue = 0.0;
	uint16_t m_id = 0;
	WeaponType_t m_weaponType = WEAPON_NONE;
	bool m_isScripted = false;
	bool m_isChainDisabled = false;
	bool m_fromXML = false;
};

/// Swords, clubs, axes and fist weapons. It can also hit the creatures at the sides of the target.
class WeaponMelee final : public Weapon {
public:
	WeaponMelee();

	void configureWeapon(ItemType &itemType) override;
	bool useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const override;

	[[nodiscard]] int32_t getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item, bool maxDamage = false) const override;
	[[nodiscard]] int32_t getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item) const override;
	[[nodiscard]] std::optional<WeaponSkillAdvance> getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) const override;
};

/// Bows, what they shoot, and what is thrown. An attack with a bow uses the weapon of the ammunition.
class WeaponDistance final : public Weapon {
public:
	WeaponDistance();

	void configureWeapon(ItemType &itemType) override;
	[[nodiscard]] bool interruptSwing() const override {
		return true;
	}
	bool useWeapon(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const override;

	[[nodiscard]] int32_t getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item, bool maxDamage = false) const override;
	[[nodiscard]] int32_t getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item) const override;
	[[nodiscard]] std::optional<WeaponSkillAdvance> getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) const override;
};

/// Wands and rods. The damage is fixed, and its type is the element of the weapon.
class WeaponWand final : public Weapon {
public:
	void configureWeapon(ItemType &itemType) override;

	[[nodiscard]] int32_t getWeaponDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item, bool maxDamage = false) const override;
	[[nodiscard]] int32_t getElementDamage(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, const std::shared_ptr<Item> &item) const override;
	[[nodiscard]] CombatType_t getElementType() const override {
		return getCombatType();
	}
	[[nodiscard]] std::optional<WeaponSkillAdvance> getSkillAdvance(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) const override;

	void setMinChange(int32_t damage) {
		m_minDamage = damage;
	}
	void setMaxChange(int32_t damage) {
		m_maxDamage = damage;
	}

private:
	int32_t m_minDamage = 0;
	int32_t m_maxDamage = 0;
};
