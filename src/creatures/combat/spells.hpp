/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"
#include "creatures/players/components/wheel/wheel_definitions.hpp"
#include "lua/creature/actions.hpp"
#include "lua/scripts/script_function.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <list>
	#include <map>
	#include <memory>
	#include <string>
	#include <string_view>
	#include <unordered_map>
	#include <vector>
#endif

class Combat;
class Creature;
class InstantSpell;
class Player;
class RuneSpell;
class Spell;
class Spells;

struct CombatDamage;
struct LuaVariant;
struct Position;

/// The vocations of a spell by their id. The flag says if the vocation is shown to the players.
using VocSpellMap = std::map<uint16_t, bool>;

/// What a monster can cast.
class BaseSpell {
public:
	BaseSpell() = default;
	virtual ~BaseSpell() = default;

	// non-copyable
	BaseSpell(const BaseSpell &) = delete;
	BaseSpell &operator=(const BaseSpell &) = delete;

	/// Without a target, as in a defense.
	virtual bool castSpell(const std::shared_ptr<Creature> &creature) = 0;
	virtual bool castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) = 0;

	SoundEffect_t soundImpactEffect = SoundEffect_t::SILENCE;
	SoundEffect_t soundCastEffect = SoundEffect_t::SPELL_OR_RUNE;
};

/// A spell built from the description in a monster file. It has no script and no costs.
class CombatSpell final : public BaseSpell {
public:
	CombatSpell(const std::shared_ptr<Combat> &combat, bool needTarget, bool needDirection);

	bool castSpell(const std::shared_ptr<Creature> &creature) override;
	bool castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) override;

private:
	void applySounds() const;

	const std::shared_ptr<Combat> m_combat;
	const bool m_needTarget;
	const bool m_needDirection;
};

/// What a player needs to cast.
struct SpellRequirements {
	uint32_t level = 0;
	uint32_t magicLevel = 0;
	bool premium = false;
	bool needWeapon = false;
	bool needLearn = false;
	VocSpellMap vocations;
};

/// A percent counts only when the fixed mana is zero.
struct SpellCosts {
	uint32_t mana = 0;
	uint32_t manaPercent = 0;
	uint32_t soul = 0;
};

/// In milliseconds, before any bonus and rate.
struct SpellCooldowns {
	uint32_t spell = 1000;
	uint32_t group = 1000;
	uint32_t secondaryGroup = 0;
	SpellGroup_t primaryGroupId = SPELLGROUP_NONE;
	SpellGroup_t secondaryGroupId = SPELLGROUP_NONE;
};

struct SpellTargeting {
	/// -1 is what the player can see.
	int32_t range = -1;
	bool aggressive = true;
	bool needTarget = false;
	bool selfTarget = false;
	bool allowOnSelf = true;
	bool pzLocked = false;
	bool blockingSolid = false;
	bool blockingCreature = false;
};

/// What the wheel adds to the spell, filled once when the server starts.
struct SpellWheelBoosts {
	using Values = std::array<int32_t, static_cast<size_t>(WheelSpellBoost_t::TOTAL_COUNT)>;

	bool upgraded = false;
	Values regular {};
	Values upgradedGrade {};
};

/// The data that instant spells and runes share. A cast of a player is a SpellCast.
class Spell : public BaseSpell {
public:
	[[nodiscard]] SpellType_t getSpellType() const {
		return m_type;
	}
	[[nodiscard]] bool isInstant() const {
		return m_type == SPELL_INSTANT;
	}

	[[nodiscard]] const std::string &getName() const {
		return m_name;
	}
	void setName(std::string_view name);
	[[nodiscard]] uint16_t getSpellId() const {
		return m_spellId;
	}
	void setSpellId(uint16_t spellId);

	/// Takes the function on the top of the Lua stack.
	bool loadScriptId();
	/// If a script gave something as the function, also when it was refused.
	[[nodiscard]] bool isLoadedScriptId() const {
		return m_isScripted;
	}

	[[nodiscard]] StanceSlot_t getStanceSlot() const {
		return m_stanceSlot;
	}
	void setStanceSlot(StanceSlot_t slot) {
		m_stanceSlot = slot;
	}
	[[nodiscard]] CombatType_t getElement() const {
		return m_element;
	}
	void setElement(CombatType_t element) {
		m_element = element;
	}
	[[nodiscard]] MonkSpell_t getMonkSpellType() const {
		return m_monkType;
	}
	void setMonkSpellType(MonkSpell_t type) {
		m_monkType = type;
	}
	[[nodiscard]] bool isBuilder() const {
		return m_monkType == MonkSpell_t::Builder;
	}
	[[nodiscard]] bool isSpender() const {
		return m_monkType == MonkSpell_t::Spender;
	}

	[[nodiscard]] SpellGroup_t getGroup() const {
		return m_cooldowns.primaryGroupId;
	}
	void setGroup(SpellGroup_t group) {
		m_cooldowns.primaryGroupId = group;
	}
	[[nodiscard]] SpellGroup_t getSecondaryGroup() const {
		return m_cooldowns.secondaryGroupId;
	}
	void setSecondaryGroup(SpellGroup_t group) {
		m_cooldowns.secondaryGroupId = group;
	}
	[[nodiscard]] uint32_t getCooldown() const {
		return m_cooldowns.spell;
	}
	void setCooldown(uint32_t cooldown) {
		m_cooldowns.spell = cooldown;
	}
	[[nodiscard]] uint32_t getGroupCooldown() const {
		return m_cooldowns.group;
	}
	void setGroupCooldown(uint32_t cooldown) {
		m_cooldowns.group = cooldown;
	}
	[[nodiscard]] uint32_t getSecondaryCooldown() const {
		return m_cooldowns.secondaryGroup;
	}
	void setSecondaryCooldown(uint32_t cooldown) {
		m_cooldowns.secondaryGroup = cooldown;
	}
	/// With the bonuses of the player and the rate of the server, as the client shows them.
	[[nodiscard]] uint32_t getEffectiveCooldown(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] uint32_t getEffectiveGroupCooldown(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] uint32_t getEffectiveSecondaryGroupCooldown(const std::shared_ptr<Player> &player) const;
	/// Starts the cooldowns of the spell, of its groups and of its pair.
	void applyCooldowns(const std::shared_ptr<Player> &player) const;

	[[nodiscard]] uint32_t getLevel() const {
		return m_requirements.level;
	}
	void setLevel(uint32_t level) {
		m_requirements.level = level;
	}
	[[nodiscard]] uint32_t getMagicLevel() const {
		return m_requirements.magicLevel;
	}
	void setMagicLevel(uint32_t magicLevel) {
		m_requirements.magicLevel = magicLevel;
	}
	[[nodiscard]] bool isPremium() const {
		return m_requirements.premium;
	}
	void setPremium(bool premium) {
		m_requirements.premium = premium;
	}
	[[nodiscard]] bool getNeedWeapon() const {
		return m_requirements.needWeapon;
	}
	void setNeedWeapon(bool needWeapon) {
		m_requirements.needWeapon = needWeapon;
	}
	[[nodiscard]] bool getNeedLearn() const {
		return m_requirements.needLearn;
	}
	void setNeedLearn(bool needLearn) {
		m_requirements.needLearn = needLearn;
	}
	[[nodiscard]] bool isLearnable() const {
		return m_requirements.needLearn;
	}
	[[nodiscard]] const VocSpellMap &getVocMap() const {
		return m_requirements.vocations;
	}
	void addVocMap(uint16_t vocationId, bool shown) {
		m_requirements.vocations[vocationId] = shown;
	}

	[[nodiscard]] uint32_t getMana() const {
		return m_costs.mana;
	}
	void setMana(uint32_t mana) {
		m_costs.mana = mana;
	}
	[[nodiscard]] uint32_t getManaPercent() const {
		return m_costs.manaPercent;
	}
	void setManaPercent(uint32_t percent) {
		m_costs.manaPercent = percent;
	}
	[[nodiscard]] uint32_t getSoulCost() const {
		return m_costs.soul;
	}
	void setSoulCost(uint32_t soul) {
		m_costs.soul = soul;
	}
	[[nodiscard]] uint32_t getBaseManaCost(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] uint32_t getManaCost(const std::shared_ptr<Player> &player) const;

	[[nodiscard]] int32_t getRange() const {
		return m_targeting.range;
	}
	void setRange(int32_t range) {
		m_targeting.range = range;
	}
	[[nodiscard]] bool getAggressive() const {
		return m_targeting.aggressive;
	}
	void setAggressive(bool aggressive) {
		m_targeting.aggressive = aggressive;
	}
	[[nodiscard]] bool getNeedTarget() const {
		return m_targeting.needTarget;
	}
	void setNeedTarget(bool needTarget) {
		m_targeting.needTarget = needTarget;
	}
	[[nodiscard]] bool getSelfTarget() const {
		return m_targeting.selfTarget;
	}
	void setSelfTarget(bool selfTarget) {
		m_targeting.selfTarget = selfTarget;
	}
	[[nodiscard]] bool getAllowOnSelf() const {
		return m_targeting.allowOnSelf;
	}
	void setAllowOnSelf(bool allow) {
		m_targeting.allowOnSelf = allow;
	}
	[[nodiscard]] bool getLockedPZ() const {
		return m_targeting.pzLocked;
	}
	void setLockedPZ(bool pzLocked) {
		m_targeting.pzLocked = pzLocked;
	}
	[[nodiscard]] bool getBlockingSolid() const {
		return m_targeting.blockingSolid;
	}
	void setBlockingSolid(bool blocking) {
		m_targeting.blockingSolid = blocking;
	}
	[[nodiscard]] bool getBlockingCreature() const {
		return m_targeting.blockingCreature;
	}
	void setBlockingCreature(bool blocking) {
		m_targeting.blockingCreature = blocking;
	}
	[[nodiscard]] bool isEnabled() const {
		return m_enabled;
	}
	void setEnabled(bool enabled) {
		m_enabled = enabled;
	}

	[[nodiscard]] bool getWheelOfDestinyUpgraded() const {
		return m_wheel.upgraded;
	}
	void setWheelOfDestinyUpgraded(bool upgraded) {
		m_wheel.upgraded = upgraded;
	}
	[[nodiscard]] int32_t getWheelOfDestinyBoost(WheelSpellBoost_t boost, WheelSpellGrade_t grade) const;
	void setWheelOfDestinyBoost(WheelSpellBoost_t boost, WheelSpellGrade_t grade, int32_t value);

	/// Applies the augments of the equipment to the damage of an instant spell.
	void getCombatDataAugment(const std::shared_ptr<Player> &player, CombatDamage &damage) const;

protected:
	explicit Spell(SpellType_t type) :
		m_type(type) { }

	[[nodiscard]] const ScriptFunction &getScript() const {
		return m_script;
	}
	/// If the script still has to be told about a change that the indexes of the registry use.
	void updateRegistry() const;

private:
	friend class Spells;

	/// What the wheel upgrade of the player adds to this spell.
	[[nodiscard]] int32_t getUpgradeBoost(const std::shared_ptr<Player> &player, WheelSpellBoost_t boost) const;
	[[nodiscard]] int64_t getAugmentCooldownReduction(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] int32_t getReducedCooldown(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] int32_t getReducedGroupCooldown(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] int32_t getReducedSecondaryCooldown(const std::shared_ptr<Player> &player) const;

	ScriptFunction m_script;
	/// The registry that has this spell in its indexes.
	Spells* m_registry = nullptr;
	std::string m_name;
	SpellRequirements m_requirements;
	SpellCosts m_costs;
	SpellCooldowns m_cooldowns;
	SpellTargeting m_targeting;
	SpellWheelBoosts m_wheel;
	CombatType_t m_element = COMBAT_NONE;
	uint16_t m_spellId = 0;
	const SpellType_t m_type;
	MonkSpell_t m_monkType = MonkSpell_t::None;
	StanceSlot_t m_stanceSlot = StanceSlot_t::None;
	bool m_enabled = true;
	bool m_isScripted = false;
};

/// A spell that is cast by its words.
class InstantSpell final : public Spell {
public:
	InstantSpell() :
		Spell(SPELL_INSTANT) { }

	bool castSpell(const std::shared_ptr<Creature> &creature) override;
	bool castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) override;

	/// Calls the function of the script.
	[[nodiscard]] bool executeCastSpell(const std::shared_ptr<Creature> &creature, const LuaVariant &variant) const;

	[[nodiscard]] bool canCast(const std::shared_ptr<Player> &player) const;
	[[nodiscard]] bool canThrowSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) const;
	[[nodiscard]] bool canThrowTo(const Position &from, const Position &to) const;

	[[nodiscard]] const std::string &getWords() const {
		return m_words;
	}
	void setWords(std::string_view words) {
		m_words = words;
	}
	[[nodiscard]] const std::string &getSeparator() const {
		return m_separator;
	}
	void setSeparator(std::string_view separator) {
		m_separator = separator;
	}
	[[nodiscard]] bool getNeedDirection() const {
		return m_needDirection;
	}
	void setNeedDirection(bool needDirection) {
		m_needDirection = needDirection;
	}
	[[nodiscard]] bool getHasParam() const {
		return m_hasParam;
	}
	void setHasParam(bool hasParam) {
		m_hasParam = hasParam;
	}
	[[nodiscard]] bool getHasPlayerNameParam() const {
		return m_hasPlayerNameParam;
	}
	void setHasPlayerNameParam(bool hasPlayerNameParam) {
		m_hasPlayerNameParam = hasPlayerNameParam;
	}
	[[nodiscard]] bool getNeedCasterTargetOrDirection() const {
		return m_needCasterTargetOrDirection;
	}
	void setNeedCasterTargetOrDirection(bool need) {
		m_needCasterTargetOrDirection = need;
	}
	[[nodiscard]] bool getOptionalTarget() const {
		return m_optionalTarget;
	}
	void setOptionalTarget(bool optionalTarget) {
		m_optionalTarget = optionalTarget;
	}
	[[nodiscard]] bool getBlockWalls() const {
		return m_checkLineOfSight;
	}
	void setBlockWalls(bool blockWalls) {
		m_checkLineOfSight = blockWalls;
	}

private:
	/// For a monster: runs the script and keeps what the stance of a player caster did.
	[[nodiscard]] bool castWithoutCosts(const std::shared_ptr<Creature> &creature, LuaVariant &variant) const;

	std::string m_words;
	std::string m_separator;
	bool m_needDirection = false;
	bool m_hasParam = false;
	bool m_hasPlayerNameParam = false;
	bool m_checkLineOfSight = true;
	bool m_needCasterTargetOrDirection = false;
	bool m_optionalTarget = false;
};

/// A spell that is cast by using an item with something. The item rules are those of an action.
class RuneSpell final : public Action, public Spell, public std::enable_shared_from_this<RuneSpell> {
public:
	RuneSpell() :
		Spell(SPELL_RUNE) { }

	ReturnValue canExecuteAction(const std::shared_ptr<Player> &player, const Position &toPos) override;
	bool hasOwnErrorHandler() override {
		return true;
	}
	std::shared_ptr<Thing> getTarget(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &targetCreature, const Position &toPosition, uint8_t toStackPos) const override;
	bool executeUse(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const Position &fromPosition, const std::shared_ptr<Thing> &target, const Position &toPosition, bool isHotkey) override;

	bool castSpell(const std::shared_ptr<Creature> &creature) override;
	bool castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) override;

	/// Calls the function of the script.
	[[nodiscard]] bool executeCastSpell(const std::shared_ptr<Creature> &creature, const LuaVariant &variant, bool isHotkey) const;
	[[nodiscard]] bool hasRuneScript() const {
		return getScript().isBound();
	}

	[[nodiscard]] uint16_t getRuneItemId() const {
		return m_runeItemId;
	}
	void setRuneItemId(uint16_t itemId);
	[[nodiscard]] uint32_t getCharges() const {
		return m_charges;
	}
	void setCharges(uint32_t charges) {
		m_charges = charges;
		m_hasCharges = m_hasCharges || charges > 0;
	}
	[[nodiscard]] bool hasCharges() const {
		return m_hasCharges;
	}

private:
	uint32_t m_charges = 0;
	uint16_t m_runeItemId = 0;
	bool m_hasCharges = false;
};

/// The registered spells.
class Spells {
public:
	Spells() = default;
	~Spells();

	// non-copyable
	Spells(const Spells &) = delete;
	Spells &operator=(const Spells &) = delete;

	static Spells &getInstance();

	/// Of the rune and the instant spell with the same name, the rune.
	[[nodiscard]] std::shared_ptr<Spell> getSpellByName(const std::string &name) const;
	[[nodiscard]] std::shared_ptr<RuneSpell> getRuneSpell(uint16_t id) const;
	[[nodiscard]] std::shared_ptr<RuneSpell> getRuneSpellByName(const std::string &name) const;
	/// The instant spell that this chat text casts.
	[[nodiscard]] std::shared_ptr<InstantSpell> getInstantSpell(const std::string &words) const;
	[[nodiscard]] std::shared_ptr<InstantSpell> getInstantSpellByName(const std::string &name) const;
	[[nodiscard]] std::shared_ptr<InstantSpell> getInstantSpellById(uint16_t spellId) const;

	/// Casts the spell of a chat message. Break: it was cast and words is what the player says. Failed: the message is consumed.
	TalkActionResult_t playerSaySpell(const std::shared_ptr<Player> &player, std::string &words, const Position* optionalTarget);

	/// The position ahead of the creature.
	static Position getCasterPosition(const std::shared_ptr<Creature> &creature, Direction direction);

	[[nodiscard]] std::list<uint16_t> getSpellsByVocation(uint16_t vocationId) const;
	/// By the order of the words.
	[[nodiscard]] const std::map<std::string, std::shared_ptr<InstantSpell>> &getInstantSpells() const {
		return m_instants;
	}
	[[nodiscard]] bool hasInstantSpell(const std::string &words) const {
		return m_instants.contains(words);
	}
	/// Does not replace a spell that has these words.
	void setInstantSpell(const std::string &words, const std::shared_ptr<InstantSpell> &instant);

	void clear();
	bool registerInstantLuaEvent(const std::shared_ptr<InstantSpell> &instant);
	bool registerRuneLuaEvent(const std::shared_ptr<RuneSpell> &rune);

	[[nodiscard]] bool isMonkShrineSpell(const std::string &spellName) const;

private:
	friend class Spell;

	using Instants = std::map<std::string, std::shared_ptr<InstantSpell>>;
	using Runes = std::map<uint16_t, std::shared_ptr<RuneSpell>>;

	struct NameHasher {
		using is_transparent = void;
		size_t operator()(std::string_view name) const noexcept;
	};
	struct NameEqual {
		using is_transparent = void;
		bool operator()(std::string_view left, std::string_view right) const noexcept;
	};
	template <typename Entry>
	using NameIndex = std::unordered_map<std::string, const Entry*, NameHasher, NameEqual>;

	/// The entries of the maps stay where they are until the spells are cleared.
	[[nodiscard]] const Instants::value_type* findByChatText(std::string_view text) const;
	void addToIndexes(const Instants::value_type &entry);
	void addToIndexes(const Runes::value_type &entry);
	void clearIndexes();
	void rebuildIndexes();

	Instants m_instants;
	Runes m_runes;

	NameIndex<Instants::value_type> m_instantsByName;
	NameIndex<Runes::value_type> m_runesByName;
	std::unordered_map<uint16_t, const Instants::value_type*> m_instantsById;
	std::unordered_map<uint16_t, const Runes::value_type*> m_runesByItemId;
	/// By the first character of the words in lower case. The longest words come first.
	std::array<std::vector<const Instants::value_type*>, 256> m_instantsByFirstCharacter;
};

constexpr auto g_spells = Spells::getInstance;
