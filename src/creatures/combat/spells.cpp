/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/combat/spells.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/combat/spell_cast.hpp"
#include "creatures/combat/spell_formulas.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/players/components/weapon_proficiency.hpp"
#include "creatures/players/components/wheel/player_wheel.hpp"
#include "creatures/players/player.hpp"
#include "enums/account_type.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/global/lua_variant.hpp"
#include "lua/scripts/scripts.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cctype>
	#include <limits>
#endif

namespace {
	/// The variant as the argument of a spell script.
	struct SpellVariantArgument {
		const LuaVariant &variant;

		void push(lua_State* L) const {
			Lua::pushVariant(L, variant);
		}
	};

	float getCooldownRate() {
		return SpellFormulas::cooldownRate(g_configManager().getFloat(RATE_SPELL_COOLDOWN));
	}

	void addCooldown(const std::shared_ptr<Player> &player, ConditionType_t type, uint32_t subId, int32_t duration) {
		player->addCondition(Condition::create(type, { .duration = duration, .subId = subId }));
	}

	/// Some spells come in pairs, and casting one makes the other wait too.
	void addPairCooldown(const std::shared_ptr<Player> &player, std::string_view name, std::string_view first, std::string_view second, int32_t cooldown) {
		if (name != first && name != second) {
			return;
		}
		const auto &other = g_spells().getSpellByName(std::string(name == first ? second : first));
		if (other) {
			addCooldown(player, CONDITION_SPELLCOOLDOWN, other->getSpellId(), SpellFormulas::pairedCooldown(cooldown, getCooldownRate()));
		}
	}

	uint8_t lowerByte(char character) {
		return static_cast<uint8_t>(std::tolower(static_cast<unsigned char>(character)));
	}

	std::string_view withoutOuterSpacesOfChat(std::string_view text) {
		text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
		text.remove_suffix(text.size() - (text.find_last_not_of(' ') + 1));
		return text;
	}

	/// False when the player has too many characters outside of a protection zone to cast.
	bool checkCharactersOutsideProtectionZone(const std::shared_ptr<Player> &player) {
		if (g_configManager().getNumber(MAX_PLAYERS_PER_ACCOUNT) <= 1 || player->getAccountType() >= ACCOUNT_TYPE_GAMEMASTER) {
			return true;
		}
		const auto &tile = player->getTile();
		if (!tile || tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
			return true;
		}

		const auto maximum = g_configManager().getNumber(MAX_PLAYERS_OUTSIDE_PZ_PER_ACCOUNT);
		int32_t outside = 0;
		for (const auto &other : g_game().getPlayersByAccount(player->getAccount())) {
			const auto &otherTile = other->getTile();
			if (other != player && otherTile && !otherTile->hasFlag(TILESTATE_PROTECTIONZONE)) {
				++outside;
			}
		}
		if (outside < maximum) {
			return true;
		}

		player->sendTextMessage(MESSAGE_FAILURE, fmt::format("You cannot cast spells while you have {} character(s) outside of a protection zone.", maximum));
		return false;
	}
}

CombatSpell::CombatSpell(const std::shared_ptr<Combat> &combat, bool needTarget, bool needDirection) :
	m_combat(combat), m_needTarget(needTarget), m_needDirection(needDirection) { }

bool CombatSpell::castSpell(const std::shared_ptr<Creature> &creature) {
	if (!m_combat) {
		return false;
	}
	applySounds();
	const Position &position = m_needDirection ? Spells::getCasterPosition(creature, creature->getDirection()) : creature->getPosition();
	m_combat->doCombat(creature, position);
	return true;
}

bool CombatSpell::castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) {
	if (!m_combat) {
		return false;
	}

	const bool hasArea = m_combat->hasArea();
	if (hasArea && !(m_needTarget && target)) {
		return castSpell(creature);
	}

	applySounds();
	if (hasArea) {
		m_combat->doCombat(creature, target->getPosition());
	} else {
		m_combat->doCombat(creature, target);
	}
	return true;
}

void CombatSpell::applySounds() const {
	if (soundCastEffect != SoundEffect_t::SILENCE) {
		m_combat->setParam(COMBAT_PARAM_CASTSOUND, soundCastEffect);
	}
	if (soundImpactEffect != SoundEffect_t::SILENCE) {
		m_combat->setParam(COMBAT_PARAM_IMPACTSOUND, soundImpactEffect);
	}
}

void Spell::setName(std::string_view name) {
	m_name = name;
	updateRegistry();
}

void Spell::setSpellId(uint16_t spellId) {
	m_spellId = spellId;
	updateRegistry();
}

void Spell::updateRegistry() const {
	// At once, and not in the next search, because other threads can search.
	if (m_registry) {
		m_registry->rebuildIndexes();
	}
}

void Spell::addVocMap(uint16_t vocationId, bool shown) {
	if (vocationId == std::numeric_limits<uint16_t>::max()) {
		g_logger().error("Vocation overflow for spell: {}", m_name);
		return;
	}
	g_logger().trace("Adding spell: {} to voc id: {}", m_name, vocationId);
	m_requirements.vocations[vocationId] = shown;
}

bool Spell::loadScriptId() {
	m_isScripted = true;
	return m_script.bindFromStack("Spell");
}

uint32_t Spell::getEffectiveCooldown(const std::shared_ptr<Player> &player) const {
	return SpellFormulas::ratedCooldown(getReducedCooldown(player), getCooldownRate());
}

uint32_t Spell::getEffectiveGroupCooldown(const std::shared_ptr<Player> &player) const {
	return SpellFormulas::ratedCooldown(getReducedGroupCooldown(player), getCooldownRate());
}

uint32_t Spell::getEffectiveSecondaryGroupCooldown(const std::shared_ptr<Player> &player) const {
	return SpellFormulas::ratedCooldown(getReducedSecondaryCooldown(player), getCooldownRate());
}

void Spell::applyCooldowns(const std::shared_ptr<Player> &player) const {
	if (const int32_t cooldown = getReducedCooldown(player); cooldown > 0) {
		addPairCooldown(player, m_name, "Terra Burst", "Ice Burst", cooldown);
		addCooldown(player, CONDITION_SPELLCOOLDOWN, m_spellId, SpellFormulas::ratedCooldown(cooldown, getCooldownRate()));
	}
	if (const int32_t cooldown = getReducedGroupCooldown(player); cooldown > 0) {
		addCooldown(player, CONDITION_SPELLGROUPCOOLDOWN, getGroup(), SpellFormulas::ratedCooldown(cooldown, getCooldownRate()));
	}
	if (const int32_t cooldown = getReducedSecondaryCooldown(player); cooldown > 0) {
		addPairCooldown(player, m_name, "Great Death Beam", "Great Energy Beam", cooldown);
		addCooldown(player, CONDITION_SPELLGROUPCOOLDOWN, getSecondaryGroup(), SpellFormulas::ratedCooldown(cooldown, getCooldownRate()));
	}
}

uint32_t Spell::getBaseManaCost(const std::shared_ptr<Player> &player) const {
	// The maximum is read only when it counts.
	return SpellFormulas::baseManaCost(m_costs.mana, m_costs.manaPercent, m_costs.mana != 0 ? 0 : player->getMaxMana());
}

uint32_t Spell::getManaCost(const std::shared_ptr<Player> &player) const {
	const int64_t reduction = static_cast<int64_t>(getUpgradeBoost(player, WheelSpellBoost_t::MANA))
		+ player->wheel().getSpellBonus(m_name, WheelSpellBoost_t::MANA);
	return SpellFormulas::reducedManaCost(getBaseManaCost(player), reduction);
}

int32_t Spell::getWheelOfDestinyBoost(WheelSpellBoost_t boost, WheelSpellGrade_t grade) const {
	const auto index = static_cast<size_t>(boost);
	if (index >= m_wheel.regular.size()) {
		g_logger().error("[{}] invalid grade value, error code: {}", __FUNCTION__, index);
		return 0;
	}
	return SpellFormulas::wheelBoost(m_wheel.regular[index], m_wheel.upgradedGrade[index], grade);
}

void Spell::setWheelOfDestinyBoost(WheelSpellBoost_t boost, WheelSpellGrade_t grade, int32_t value) {
	const auto index = static_cast<size_t>(boost);
	if (index >= m_wheel.regular.size()) {
		g_logger().error("[{}] invalid grade value, error code: {}", __FUNCTION__, index);
		return;
	}
	if (grade == WheelSpellGrade_t::REGULAR) {
		m_wheel.regular[index] = value;
	} else if (grade == WheelSpellGrade_t::UPGRADED) {
		m_wheel.upgradedGrade[index] = value;
	}
}

void Spell::getCombatDataAugment(const std::shared_ptr<Player> &player, CombatDamage &damage) const {
	if (damage.instantSpellName.empty()) {
		return;
	}

	for (const auto &item : player->getEquippedAugmentItems()) {
		for (const auto &augment : item->getAugmentsBySpellName(damage.instantSpellName)) {
			if (augment->value == 0) {
				continue;
			}
			switch (augment->type) {
				case Augment_t::IncreasedDamage:
				case Augment_t::PowerfulImpact:
				case Augment_t::StrongImpact:
				case Augment_t::BaseDamage:
				case Augment_t::BaseHealing: {
					// The share of the damage of now, so the augments add up on each other.
					const double share = player->getAugmentableShare(damage);
					damage.primary.value += SpellFormulas::augmentedAmount(damage.primary.value, augment->value, share);
					damage.secondary.value += SpellFormulas::augmentedAmount(damage.secondary.value, augment->value, share);
					break;
				}
				case Augment_t::LifeLeech:
					damage.lifeLeech += augment->value * 100;
					break;
				case Augment_t::ManaLeech:
					damage.manaLeech += augment->value * 100;
					break;
				case Augment_t::CriticalExtraDamage:
					damage.criticalDamage += augment->value * 100;
					break;
				default:
					break;
			}
		}
	}
}

int32_t Spell::getUpgradeBoost(const std::shared_ptr<Player> &player, WheelSpellBoost_t boost) const {
	if (!m_wheel.upgraded) {
		return 0;
	}
	const auto grade = player->wheel().getSpellUpgrade(m_name);
	return grade == WheelSpellGrade_t::NONE ? 0 : getWheelOfDestinyBoost(boost, grade);
}

int64_t Spell::getAugmentCooldownReduction(const std::shared_ptr<Player> &player) const {
	int64_t reduction = 0;
	// An item is listed once for each cooldown augment that it has, and so counts that many times.
	for (const auto &item : player->getEquippedAugmentItemsByType(Augment_t::Cooldown)) {
		for (const auto &augment : item->getAugmentsBySpellNameAndType(m_name, Augment_t::Cooldown)) {
			reduction += augment->value;
		}
	}
	return reduction;
}

int32_t Spell::getReducedCooldown(const std::shared_ptr<Player> &player) const {
	if (m_cooldowns.spell == 0) {
		return 0;
	}
	const int64_t reduction = static_cast<int64_t>(getUpgradeBoost(player, WheelSpellBoost_t::COOLDOWN))
		+ player->wheel().getSpellBonus(m_name, WheelSpellBoost_t::COOLDOWN)
		+ player->weaponProficiency().getSpellBonus(m_spellId, WeaponProficiencySpellBoost_t::COOLDOWN)
		+ getAugmentCooldownReduction(player);
	return SpellFormulas::reducedSpellCooldown(m_cooldowns.spell, reduction);
}

int32_t Spell::getReducedGroupCooldown(const std::shared_ptr<Player> &player) const {
	if (m_cooldowns.group == 0) {
		return 0;
	}
	return SpellFormulas::reducedGroupCooldown(m_cooldowns.group, getUpgradeBoost(player, WheelSpellBoost_t::GROUP_COOLDOWN));
}

int32_t Spell::getReducedSecondaryCooldown(const std::shared_ptr<Player> &player) const {
	if (m_cooldowns.secondaryGroup == 0) {
		return 0;
	}
	const int64_t reduction = static_cast<int64_t>(getUpgradeBoost(player, WheelSpellBoost_t::SECONDARY_GROUP_COOLDOWN))
		+ player->wheel().getSpellBonus(m_name, WheelSpellBoost_t::SECONDARY_GROUP_COOLDOWN)
		+ player->wheel().getFocusMasterySecondaryGroupCooldownReduction(m_name, getSecondaryGroup());
	return SpellFormulas::reducedGroupCooldown(m_cooldowns.secondaryGroup, reduction);
}

bool InstantSpell::castSpell(const std::shared_ptr<Creature> &creature) {
	LuaVariant variant;
	variant.instantName = getName();

	if (m_needCasterTargetOrDirection) {
		const auto &target = creature->getAttackedCreature();
		if (!target || target->getHealth() <= 0 || !canThrowSpell(creature, target)) {
			return false;
		}
		variant.type = VARIANT_NUMBER;
		variant.number = target->getID();
	} else {
		variant.type = VARIANT_POSITION;
		variant.pos = m_needDirection ? Spells::getCasterPosition(creature, creature->getDirection()) : creature->getPosition();
	}
	return castWithoutCosts(creature, variant);
}

bool InstantSpell::castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) {
	if (!getNeedTarget()) {
		return castSpell(creature);
	}

	LuaVariant variant;
	variant.instantName = getName();
	variant.type = VARIANT_NUMBER;
	variant.number = target ? target->getID() : 0;
	return castWithoutCosts(creature, variant);
}

bool InstantSpell::executeCastSpell(const std::shared_ptr<Creature> &creature, const LuaVariant &variant) const {
	// onCastSpell(creature, variant)
	const auto describeCaller = [this, &creature] {
		return fmt::format("[InstantSpell::executeCastSpell - Creature {} words {}] ", creature->getName(), m_words);
	};
	return getScript().callForAnswer(describeCaller, creature, SpellVariantArgument { variant });
}

bool InstantSpell::canCast(const std::shared_ptr<Player> &player) const {
	if (player->hasFlag(PlayerFlags_t::CannotUseSpells)) {
		return false;
	}
	if (player->hasFlag(PlayerFlags_t::IgnoreSpellCheck)) {
		return true;
	}
	if (g_configManager().getBoolean(LEARN_SPELLS) || getNeedLearn()) {
		return player->hasLearnedInstantSpell(getName());
	}
	return getVocMap().empty() || getVocMap().contains(player->getVocationId());
}

bool InstantSpell::canThrowSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) const {
	return canThrowTo(creature->getPosition(), target->getPosition());
}

bool InstantSpell::canThrowTo(const Position &from, const Position &to) const {
	if (from.z != to.z) {
		return false;
	}
	const auto sight = m_checkLineOfSight ? SightLine_CheckSightLineAndFloor : SightLine_NoCheck;
	const int32_t range = getRange();
	if (range == -1) {
		return g_game().map.canThrowObjectTo(from, to, sight);
	}
	return g_game().map.canThrowObjectTo(from, to, sight, range, range);
}

bool InstantSpell::castWithoutCosts(const std::shared_ptr<Creature> &creature, LuaVariant &variant) const {
	const auto &player = creature->getPlayer();
	if (player) {
		variant.elementalSpellCast = player->createElementalSpellCastSnapshot(getElement());
		variant.instantSpellCastToken = player->beginInstantSpellCast(variant.type == VARIANT_NUMBER ? variant.number : 0);
	}
	if (!executeCastSpell(creature, variant)) {
		return false;
	}
	if (player) {
		player->commitElementalSpellCast(variant.elementalSpellCast);
	}
	return true;
}

ReturnValue RuneSpell::canExecuteAction(const std::shared_ptr<Player> &player, const Position &toPos) {
	if (player->hasFlag(PlayerFlags_t::CannotUseSpells)) {
		return RETURNVALUE_CANNOTUSETHISOBJECT;
	}
	if (const ReturnValue result = Action::canExecuteAction(player, toPos); result != RETURNVALUE_NOERROR) {
		return result;
	}
	// A slot of the inventory.
	if (toPos.x == 0xFFFF) {
		if (getNeedTarget()) {
			return RETURNVALUE_CANONLYUSETHISRUNEONCREATURES;
		}
		if (!getSelfTarget()) {
			return RETURNVALUE_NOTENOUGHROOM;
		}
	}
	return RETURNVALUE_NOERROR;
}

std::shared_ptr<Thing> RuneSpell::getTarget(const std::shared_ptr<Player> &, const std::shared_ptr<Creature> &targetCreature, const Position &, uint8_t) const {
	return targetCreature;
}

bool RuneSpell::executeUse(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const Position &, const std::shared_ptr<Thing> &target, const Position &toPosition, bool isHotkey) {
	const auto &creature = target ? target->getCreature() : nullptr;
	SpellCast cast(player, shared_from_this());
	return cast.useRune({ .item = item, .creature = creature, .toPosition = toPosition, .isHotkey = isHotkey });
}

bool RuneSpell::castSpell(const std::shared_ptr<Creature> &creature) {
	return castSpell(creature, creature);
}

bool RuneSpell::castSpell(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Creature> &target) {
	LuaVariant variant;
	variant.runeName = getName();
	variant.type = VARIANT_NUMBER;
	variant.number = target ? target->getID() : 0;
	return executeCastSpell(creature, variant, false);
}

bool RuneSpell::executeCastSpell(const std::shared_ptr<Creature> &creature, const LuaVariant &variant, bool isHotkey) const {
	// The function of a rune also receives if a hotkey used it.
	const auto describeCaller = [this, &creature] {
		return fmt::format("[RuneSpell::executeCastSpell - Creature {} runeId {}] ", creature->getName(), m_runeItemId);
	};
	return getScript().callForAnswer(describeCaller, creature, SpellVariantArgument { variant }, isHotkey);
}

void RuneSpell::setRuneItemId(uint16_t itemId) {
	m_runeItemId = itemId;
	updateRegistry();
}

size_t Spells::NameHasher::operator()(std::string_view name) const noexcept {
	// FNV-1a, so the search does not build a text in lower case.
	uint64_t hash = 14695981039346656037ULL;
	for (const char character : name) {
		hash = (hash ^ lowerByte(character)) * 1099511628211ULL;
	}
	return static_cast<size_t>(hash);
}

bool Spells::NameEqual::operator()(std::string_view left, std::string_view right) const noexcept {
	return left.size() == right.size() && SpellFormulas::startsWithWords(left, right);
}

Spells::~Spells() {
	clear();
}

Spells &Spells::getInstance() {
	return inject<Spells>();
}

std::shared_ptr<Spell> Spells::getSpellByName(const std::string &name) const {
	if (auto rune = getRuneSpellByName(name)) {
		return rune;
	}
	return getInstantSpellByName(name);
}

std::shared_ptr<RuneSpell> Spells::getRuneSpell(uint16_t id) const {
	if (const auto it = m_runes.find(id); it != m_runes.end()) {
		return it->second;
	}
	const auto it = m_runesByItemId.find(id);
	return it != m_runesByItemId.end() ? it->second->second : nullptr;
}

std::shared_ptr<RuneSpell> Spells::getRuneSpellByName(const std::string &name) const {
	const auto it = m_runesByName.find(std::string_view(name));
	return it != m_runesByName.end() ? it->second->second : nullptr;
}

std::shared_ptr<InstantSpell> Spells::getInstantSpell(const std::string &words) const {
	const auto* entry = findByChatText(words);
	return entry ? entry->second : nullptr;
}

std::shared_ptr<InstantSpell> Spells::getInstantSpellByName(const std::string &name) const {
	const auto it = m_instantsByName.find(std::string_view(name));
	return it != m_instantsByName.end() ? it->second->second : nullptr;
}

std::shared_ptr<InstantSpell> Spells::getInstantSpellById(uint16_t spellId) const {
	const auto it = m_instantsById.find(spellId);
	return it != m_instantsById.end() ? it->second->second : nullptr;
}

TalkActionResult_t Spells::playerSaySpell(const std::shared_ptr<Player> &player, std::string &words, const Position* optionalTarget) {
	const auto text = withoutOuterSpacesOfChat(words);
	const auto* entry = findByChatText(text);
	if (!entry) {
		return TALKACTION_CONTINUE;
	}

	// A copy, because the script can load all the spells again.
	const std::shared_ptr<InstantSpell> instant = entry->second;

	std::string parameter;
	if (instant->getHasParam()) {
		const auto parsed = SpellFormulas::parseParameter(text.substr(instant->getWords().size()));
		if (!parsed) {
			return TALKACTION_CONTINUE;
		}
		parameter = *parsed;
	}

	// Only now it is known that the text is a spell. Anything else is chat, which these two do not stop.
	if (!checkCharactersOutsideProtectionZone(player)) {
		return TALKACTION_FAILED;
	}
	if (player->hasCondition(CONDITION_FEARED)) {
		player->sendTextMessage(MESSAGE_FAILURE, "You are feared.");
		return TALKACTION_FAILED;
	}

	if (instant->getName() == "Find Person" && !player->canExiva(parameter)) {
		player->sendTextMessage(MESSAGE_TRADE, "The character you are trying to find with Exiva is currently protected from your spell.");
		return TALKACTION_FAILED;
	}

	SpellCast cast(player, instant);
	if (!cast.castInstant(parameter, optionalTarget)) {
		return TALKACTION_FAILED;
	}

	// The words that the spell has after the cast, which its script can change.
	words = instant->getWords();
	if (instant->getHasParam() && !parameter.empty()) {
		words += " \"" + parameter + "\"";
	}
	return TALKACTION_BREAK;
}

Position Spells::getCasterPosition(const std::shared_ptr<Creature> &creature, Direction direction) {
	return getNextPosition(direction, creature->getPosition());
}

std::list<uint16_t> Spells::getSpellsByVocation(uint16_t vocationId) const {
	std::list<uint16_t> spellIds;
	for (const auto &[words, instant] : m_instants) {
		const auto &vocations = instant->getVocMap();
		if (const auto it = vocations.find(vocationId); it != vocations.end() && it->second) {
			spellIds.push_back(instant->getSpellId());
		}
	}
	return spellIds;
}

void Spells::setInstantSpell(const std::string &words, const std::shared_ptr<InstantSpell> &instant) {
	const auto [it, inserted] = m_instants.try_emplace(words, instant);
	if (inserted) {
		instant->m_registry = this;
		addToIndexes(*it);
	}
}

void Spells::clear() {
	// A script can keep a spell after this.
	for (const auto &[words, instant] : m_instants) {
		instant->m_registry = nullptr;
	}
	for (const auto &[itemId, rune] : m_runes) {
		rune->m_registry = nullptr;
	}
	clearIndexes();
	m_instants.clear();
	m_runes.clear();
}

bool Spells::registerInstantLuaEvent(const std::shared_ptr<InstantSpell> &instant) {
	if (!instant) {
		return false;
	}

	const std::string &words = instant->getWords();
	if (words.empty()) {
		g_logger().error("[Spells::registerInstantLuaEvent] - Missing register word for spell with name {}", instant->getName());
		return false;
	}
	if (hasInstantSpell(words)) {
		g_logger().warn("[Spells::registerInstantLuaEvent] - Duplicate registered instant spell with words: {}, on spell with name: {}", words, instant->getName());
		return false;
	}

	setInstantSpell(words, instant);
	return true;
}

bool Spells::registerRuneLuaEvent(const std::shared_ptr<RuneSpell> &rune) {
	if (!rune) {
		return false;
	}

	const auto [it, inserted] = m_runes.try_emplace(rune->getRuneItemId(), rune);
	if (!inserted) {
		g_logger().warn("[{}] duplicate registered rune with id: {}, for script: {}", __FUNCTION__, rune->getRuneItemId(), g_scripts().getScriptInterface().getLoadingScriptName());
		return false;
	}

	rune->m_registry = this;
	addToIndexes(*it);
	return true;
}

bool Spells::isMonkShrineSpell(std::string_view spellName) const {
	return spellName == "Mystic Repulse" || spellName == "Forceful Uppercut" || spellName == "Focus Harmony";
}

const Spells::Instants::value_type* Spells::findByChatText(std::string_view text) const {
	if (text.empty()) {
		return nullptr;
	}
	for (const auto* entry : m_instantsByFirstCharacter[lowerByte(text.front())]) {
		const std::string_view words = entry->second->getWords();
		// The first match is the longest one. When it refuses the rest of the text, no shorter spell takes it.
		if (SpellFormulas::startsWithWords(text, words)) {
			return SpellFormulas::acceptsTextAfterWords(text.substr(words.size()), entry->second->getHasParam()) ? entry : nullptr;
		}
	}
	return nullptr;
}

void Spells::addToIndexes(const Instants::value_type &entry) {
	// Of the spells with the same name or id, the first one by the words wins.
	const auto keepFirst = [&entry](auto &index, const auto &key) {
		const auto [it, inserted] = index.try_emplace(key, &entry);
		if (!inserted && entry.first < it->second->first) {
			it->second = &entry;
		}
	};
	keepFirst(m_instantsByName, entry.second->getName());
	keepFirst(m_instantsById, entry.second->getSpellId());

	// The chat is matched against the words that the spell has now, and a script can change them after the registration.
	const std::string &words = entry.second->getWords();
	if (words.empty()) {
		return;
	}
	auto &candidates = m_instantsByFirstCharacter[lowerByte(words.front())];
	const auto place = std::ranges::upper_bound(candidates, &entry, [](const auto* left, const auto* right) {
		const auto leftSize = left->second->getWords().size();
		const auto rightSize = right->second->getWords().size();
		return leftSize != rightSize ? leftSize > rightSize : left->first < right->first;
	});
	candidates.insert(place, &entry);
}

void Spells::addToIndexes(const Runes::value_type &entry) {
	const auto keepFirst = [&entry](auto &index, const auto &key) {
		const auto [it, inserted] = index.try_emplace(key, &entry);
		if (!inserted && entry.first < it->second->first) {
			it->second = &entry;
		}
	};
	keepFirst(m_runesByName, entry.second->getName());
	keepFirst(m_runesByItemId, entry.second->getRuneItemId());
}

void Spells::clearIndexes() {
	m_instantsByName.clear();
	m_runesByName.clear();
	m_instantsById.clear();
	m_runesByItemId.clear();
	for (auto &candidates : m_instantsByFirstCharacter) {
		candidates.clear();
	}
}

void Spells::rebuildIndexes() {
	clearIndexes();
	for (const auto &entry : m_instants) {
		addToIndexes(entry);
	}
	for (const auto &entry : m_runes) {
		addToIndexes(entry);
	}
}
