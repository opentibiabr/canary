/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/player.hpp"

#include "account/account.hpp"
#include "config/configmanager.hpp"
#include "core.hpp"
#include "creatures/appearance/mounts/mounts.hpp"
#include "creatures/appearance/attached_effects/attached_effects.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/conditions/appearance.hpp"
#include "creatures/interactions/chat.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/npcs/npc.hpp"
#include "creatures/players/grouping/party.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "creatures/players/storages/storages.hpp"
#include "creatures/players/components/player_forge_history.hpp"
#include "creatures/players/components/pvp/expert_pvp.hpp"
#include "server/network/protocol/protocolgame.hpp"
#include "enums/account_errors.hpp"
#include "enums/account_group_type.hpp"
#include "enums/account_type.hpp"
#include "enums/imbuement.hpp"
#include "enums/object_category.hpp"
#include "enums/player_blessings.hpp"
#include "enums/player_icons.hpp"
#include "enums/player_cyclopedia.hpp"
#include "game/game.hpp"
#include "game/modal_window/modal_window.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "game/scheduling/events_scheduler.hpp"

#include "game/scheduling/save_manager.hpp"
#include "game/scheduling/task.hpp"
#include "grouping/familiars.hpp"
#include "grouping/guild.hpp"
#include "io/iobestiary.hpp"
#include "io/iologindata.hpp"
#include "io/ioprey.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "items/bed.hpp"
#include "items/containers/depot/depotchest.hpp"
#include "items/containers/depot/depotlocker.hpp"
#include "items/containers/inbox/inbox.hpp"
#include "items/containers/rewards/reward.hpp"
#include "items/containers/rewards/rewardchest.hpp"
#include "items/items_classification.hpp"
#include "items/weapons/weapons.hpp"
#include "lib/metrics/metrics.hpp"
#include "utils/batch_update.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/creature/actions.hpp"
#include "lua/creature/creatureevent.hpp"
#include "lua/creature/events.hpp"
#include "lua/creature/movement.hpp"
#include "map/spectators.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "creatures/players/components/wheel/wheel_definitions.hpp"
#include "creatures/players/livestream/livestream.hpp"
#include "creatures/combat/spells.hpp"
#include "utils/tools.hpp"

namespace {
	constexpr uint16_t MASTER_OF_FLAMES_SPELL_ID = 304;
	constexpr uint16_t MASTER_OF_THUNDER_SPELL_ID = 305;
	constexpr uint16_t MASTER_OF_DECAY_SPELL_ID = 306;

	[[nodiscard]] constexpr CombatType_t getElementalStanceType(uint16_t spellId) {
		switch (spellId) {
			case MASTER_OF_FLAMES_SPELL_ID:
				return COMBAT_FIREDAMAGE;
			case MASTER_OF_THUNDER_SPELL_ID:
				return COMBAT_ENERGYDAMAGE;
			case MASTER_OF_DECAY_SPELL_ID:
				return COMBAT_DEATHDAMAGE;
			default:
				return COMBAT_NONE;
		}
	}

	[[nodiscard]] constexpr int32_t getLordOfDestructionElementalBonus(uint8_t stage) {
		switch (stage) {
			case 0:
				return 0;
			case 1:
				return 2;
			case 2:
				return 3;
			default:
				return 4;
		}
	}

	[[nodiscard]] constexpr int32_t getLordOfDestructionDecayBonus(uint8_t stage) {
		switch (stage) {
			case 0:
				return 0;
			case 1:
				return 1500;
			case 2:
				return 2550;
			default:
				return 3000;
		}
	}

	[[nodiscard]] double getItemImbuementSkillEquipment(const std::shared_ptr<Item> &item, uint16_t skill) {
		double imbuementSkill = 0.0;
		for (uint8_t slotid = 0; slotid < item->getImbuementSlot(); slotid++) {
			ImbuementInfo imbuementInfo;
			if (!item->getImbuementInfo(slotid, &imbuementInfo) || !imbuementInfo.imbuement) {
				continue;
			}

			imbuementSkill += imbuementInfo.imbuement->skills[skill] / 10000.0;
		}

		return imbuementSkill;
	}

	[[nodiscard]] bool hasMatchingImbuementInOtherSlot(const std::shared_ptr<Item> &item, uint8_t ignoredSlot, const Imbuement* imbuement) {
		for (uint8_t slot = 0; slot < item->getImbuementSlot(); slot++) {
			if (slot == ignoredSlot) {
				continue;
			}

			ImbuementInfo existingImbuement;
			if (!item->getImbuementInfo(slot, &existingImbuement) || !existingImbuement.imbuement) {
				continue;
			}

			if (existingImbuement.imbuement->getName() == imbuement->getName()) {
				return true;
			}
		}

		return false;
	}

	[[nodiscard]] uint32_t appendMatchingItem(
		const std::shared_ptr<Item> &item,
		uint16_t itemId,
		int32_t subType,
		std::vector<std::shared_ptr<Item>> &itemList
	) {
		if (!item || item->getID() != itemId) {
			return 0;
		}

		const auto itemCount = Item::countByType(item, subType);
		if (itemCount > 0) {
			itemList.push_back(item);
		}
		return itemCount;
	}
}

MuteCountMap Player::muteCountMap;

/**
 * @brief Unit test constructor.
 *
 * This constructor is intended for unit testing only.
 * For full documentation and usage notes, see the function declaration.
 */
Player::Player() :
	m_wheelPlayer(*this),
	m_playerAchievement(*this),
	m_playerBadge(*this),
	m_playerCyclopedia(*this),
	m_playerTitle(*this),
	m_playerVIP(*this),
	m_animusMastery(*this),
	m_playerAttachedEffects(*this),
	m_storage(*this),
	m_forgeHistoryPlayer(*this),
	m_weaponProficiency(*this) {
}

Player::Player(std::shared_ptr<ProtocolGame> p) :
	lastPing(OTSYS_TIME()),
	lastPong(lastPing),
	inbox(std::make_shared<Inbox>(ITEM_INBOX)),
	client(std::move(p)),
	m_wheelPlayer(*this),
	m_playerAchievement(*this),
	m_playerBadge(*this),
	m_playerCyclopedia(*this),
	m_playerTitle(*this),
	m_playerVIP(*this),
	m_animusMastery(*this),
	m_playerAttachedEffects(*this),
	m_storage(*this),
	m_forgeHistoryPlayer(*this),
	m_weaponProficiency(*this) {
	baseCritical.chance = g_configManager().getFloat(PLAYER_BASE_CRITICAL_CHANCE);
	baseCritical.damage = g_configManager().getFloat(PLAYER_BASE_CRITICAL_DAMAGE);
	m_wheelPlayer.init();
	m_animusMastery.init();
}

Player::~Player() {
	for (const auto &item : inventory) {
		if (item) {
			item->resetParent();
			item->stopDecaying();
		}
	}

	for (const auto &[depotId, depotLocker] : depotLockerMap) {
		if (depotId == 0) {
			continue;
		}

		depotLocker->removeInbox(inbox);
	}

	setWriteItem(nullptr);
	setEditHouse(nullptr);
	logged = false;
}

bool Player::setVocation(uint16_t vocId) {
	const auto &voc = g_vocations().getVocation(vocId);
	if (!voc) {
		return false;
	}
	vocation = voc;

	updateRegeneration();
	pruneStances();
	g_game().addPlayerVocation(static_self_cast<Player>());
	return true;
}

uint16_t Player::getVocationId() const {
	return vocation->getId();
}

bool Player::isPushable() {
	if (hasFlag(PlayerFlags_t::CannotBePushed)) {
		return false;
	}
	return Creature::isPushable();
}

std::shared_ptr<Task> Player::createPlayerTask(uint32_t delay, std::function<void(void)> f, const std::string &context) {
	return std::make_shared<Task>(std::move(f), context, delay);
}

uint32_t Player::playerFirstID = 0x10000000;
uint32_t Player::playerLastID = 0x50000000;
uint32_t Player::getFirstID() {
	return playerFirstID;
}
uint32_t Player::getLastID() {
	return playerLastID;
}

void Player::setID() {
	// guid = player id from database
	if (id == 0 && guid != 0) {
		id = getFirstID() + guid;
		if (id == std::numeric_limits<uint32_t>::max()) {
			g_logger().error("[{}] Player {} has max 'id' value of uint32_t", __FUNCTION__, getName());
		}
	}
}

std::string Player::getDescription(int32_t lookDistance) {
	std::ostringstream s;
	std::string subjectPronoun = getSubjectPronoun();
	capitalizeWords(subjectPronoun);
	const auto playerTitle = title().getCurrentTitle() == 0 ? "" : (", " + title().getCurrentTitleName());

	if (lookDistance == -1) {
		s << "yourself" << playerTitle << ".";

		if (group->access) {
			s << " You are " << group->name << '.';
		} else if (vocation->getId() != VOCATION_NONE) {
			s << " You are " << vocation->getVocDescription() << '.';
		} else {
			s << " You have no vocation.";
		}

		if (!loyaltyTitle.empty()) {
			s << " You are a " << loyaltyTitle << ".";
		}

		if (isVip()) {
			s << " You are VIP.";
		}
	} else {
		s << name;
		if (!group->access) {
			s << " (Level " << level << ')';
		}

		s << playerTitle << ". " << subjectPronoun;

		if (group->access) {
			s << " " << getSubjectVerb() << " " << group->name << '.';
		} else if (vocation->getId() != VOCATION_NONE) {
			s << " " << getSubjectVerb() << " " << vocation->getVocDescription() << '.';
		} else {
			s << " has no vocation.";
		}

		if (!loyaltyTitle.empty()) {
			std::string article = "a";
			if (loyaltyTitle[0] == 'A' || loyaltyTitle[0] == 'E' || loyaltyTitle[0] == 'I' || loyaltyTitle[0] == 'O' || loyaltyTitle[0] == 'U') {
				article = "an";
			}
			s << " " << subjectPronoun << " " << getSubjectVerb() << " " << article << " " << loyaltyTitle << ".";
		}

		if (isVip()) {
			s << " " << subjectPronoun << " " << getSubjectVerb() << " VIP.";
		}
	}

	if (m_party) {
		if (lookDistance == -1) {
			s << " Your party has ";
		} else {
			s << " " << subjectPronoun << " " << getSubjectVerb() << " in a party with ";
		}

		const size_t memberCount = m_party->getMemberCount() + 1;
		if (memberCount == 1) {
			s << "1 member and ";
		} else {
			s << memberCount << " members and ";
		}

		const size_t invitationCount = m_party->getInvitationCount();
		if (invitationCount == 1) {
			s << "1 pending invitation.";
		} else {
			s << invitationCount << " pending invitations.";
		}
	}

	if (guild && guildRank) {
		const size_t memberCount = guild->getMemberCount();
		if (memberCount >= 1000) {
			s << "";
			return s.str();
		}

		if (lookDistance == -1) {
			s << " You are ";
		} else {
			s << " " << subjectPronoun << " " << getSubjectVerb() << " ";
		}

		s << guildRank->name << " of the " << guild->getName();
		if (!guildNick.empty()) {
			s << " (" << guildNick << ')';
		}

		if (memberCount == 1) {
			s << ", which has 1 member, " << guild->getMembersOnline().size() << " of them online.";
		} else {
			s << ", which has " << memberCount << " members, " << guild->getMembersOnline().size() << " of them online.";
		}
	}
	return s.str();
}

std::shared_ptr<Item> Player::getInventoryItem(Slots_t slot) const {
	if (slot < CONST_SLOT_FIRST || slot > CONST_SLOT_LAST) {
		return nullptr;
	}
	return inventory[slot];
}

bool Player::isItemAbilityEnabled(Slots_t slot) const {
	return inventoryAbilities[slot];
}

void Player::setItemAbility(Slots_t slot, bool enabled) {
	inventoryAbilities[slot] = enabled;
}

void Player::setVarSkill(skills_t skill, int32_t modifier) {
	varSkills[skill] += modifier;
}

bool Player::isSuppress(ConditionType_t conditionType, bool attackerPlayer) const {
	auto minDelay = g_configManager().getNumber(MIN_DELAY_BETWEEN_CONDITIONS);
	if (IsConditionSuppressible(conditionType) && checkLastConditionTimeWithin(conditionType, minDelay)) {
		return true;
	}

	auto conditionId = static_cast<size_t>(conditionType);
	return (m_conditionSuppressionCount[conditionId] > 0);
}

void Player::addConditionSuppressions(const std::array<ConditionType_t, ConditionType_t::CONDITION_COUNT> &addConditions) {
	for (auto conditionType : addConditions) {
		auto conditionId = static_cast<size_t>(conditionType);
		if (conditionId >= ConditionType_t::CONDITION_COUNT) {
			continue;
		}
		if (m_conditionSuppressionCount[conditionId] < UINT8_MAX) {
			m_conditionSuppressionCount[conditionId]++;
		}
	}
}

void Player::removeConditionSuppressions(const std::vector<ConditionType_t> &toRemoveConditions) {
	for (auto conditionType : toRemoveConditions) {
		if (conditionType == ConditionType_t::CONDITION_NONE) {
			continue;
		}
		auto conditionSize = static_cast<size_t>(conditionType);
		if (conditionSize >= ConditionType_t::CONDITION_COUNT) {
			continue;
		}
		if (m_conditionSuppressionCount[conditionSize] > 0) {
			m_conditionSuppressionCount[conditionSize]--;
			if (m_conditionSuppressionCount[conditionSize] == 0) {
				sendIcons();
			}
		}
	}
}

uint16_t Player::getWeaponId(bool ignoreAmmo /* = false */) const {
	const auto &weapon = getWeapon(ignoreAmmo);
	if (!weapon) {
		return 0;
	}

	return weapon->getID();
}

uint16_t Player::refreshEquippedWeaponProficiency(Slots_t excludedSlot /* = CONST_SLOT_WHEREEVER */, bool sendUpdate /* = true */) {
	weaponProficiency().clearAllStats();

	std::shared_ptr<Item> weapon;
	if (excludedSlot != CONST_SLOT_LEFT) {
		weapon = getWeapon(CONST_SLOT_LEFT, true);
	}
	if (!weapon && excludedSlot != CONST_SLOT_RIGHT) {
		weapon = getWeapon(CONST_SLOT_RIGHT, true);
	}

	const auto weaponId = weapon ? weapon->getID() : 0;
	if (weaponId != 0) {
		weaponProficiency().applyPerks(weaponId, false);
	}
	if (sendUpdate) {
		sendWeaponProficiency(weaponId);
	}
	return weaponId;
}

std::shared_ptr<Item> Player::getWeapon(Slots_t slot, bool ignoreAmmo) const {
	const auto &item = inventory[slot];
	if (!item) {
		return nullptr;
	}

	const WeaponType_t &weaponType = item->getWeaponType();
	if (weaponType == WEAPON_NONE || weaponType == WEAPON_SHIELD || weaponType == WEAPON_AMMO) {
		return nullptr;
	}

	if (!ignoreAmmo && (weaponType == WEAPON_DISTANCE || weaponType == WEAPON_MISSILE)) {
		const ItemType &it = Item::items[item->getID()];
		if (it.ammoType != AMMO_NONE) {
			return getQuiverAmmoOfType(it);
		}
	}

	return item;
}

bool Player::hasQuiverEquipped() const {
	const auto &quiver = inventory[CONST_SLOT_RIGHT];
	return quiver && quiver->isQuiver() && quiver->getContainer();
}

bool Player::hasWeaponDistanceEquipped() const {
	const auto &item = inventory[CONST_SLOT_LEFT];
	return item && item->getWeaponType() == WEAPON_DISTANCE;
}

std::shared_ptr<Item> Player::getQuiverAmmoOfType(const ItemType &it) const {
	if (!hasQuiverEquipped()) {
		return nullptr;
	}

	const auto &quiver = inventory[CONST_SLOT_RIGHT];
	for (const auto &container = quiver->getContainer();
	     const auto &ammoItem : container->getItemList()) {
		if (ammoItem->getAmmoType() == it.ammoType) {
			if (level >= Item::items[ammoItem->getID()].minReqLevel) {
				return ammoItem;
			}
		}
	}
	return nullptr;
}

std::shared_ptr<Item> Player::getWeapon(bool ignoreAmmo /* = false*/) const {
	const auto &itemLeft = getWeapon(CONST_SLOT_LEFT, ignoreAmmo);
	if (itemLeft) {
		return itemLeft;
	}

	const auto &itemRight = getWeapon(CONST_SLOT_RIGHT, ignoreAmmo);
	if (itemRight) {
		return itemRight;
	}
	return nullptr;
}

WeaponType_t Player::getWeaponType() const {
	const auto &item = getWeapon();
	if (!item) {
		return WEAPON_NONE;
	}
	return item->getWeaponType();
}

int32_t Player::getWeaponSkill(const std::shared_ptr<Item> &item) const {
	if (!item) {
		return getSkillLevel(SKILL_FIST);
	}

	int32_t attackSkill;

	const WeaponType_t &weaponType = item->getWeaponType();
	switch (weaponType) {
		case WEAPON_FIST: {
			attackSkill = getSkillLevel(SKILL_FIST);
			break;
		}
		case WEAPON_SWORD: {
			attackSkill = getSkillLevel(SKILL_SWORD);
			break;
		}

		case WEAPON_CLUB: {
			attackSkill = getSkillLevel(SKILL_CLUB);
			break;
		}

		case WEAPON_AXE: {
			attackSkill = getSkillLevel(SKILL_AXE);
			break;
		}

		case WEAPON_MISSILE:
		case WEAPON_DISTANCE: {
			attackSkill = getSkillLevel(SKILL_DISTANCE);
			break;
		}

		default: {
			attackSkill = 0;
			break;
		}
	}
	return attackSkill;
}

uint16_t Player::getDistanceAttackSkill(const int32_t attackSkill, const int32_t weaponAttack) const {
	// Correct calculation of getWeaponSkill function (getMaxWeaponDamage) for Paladins
	const double skillFactor = (attackSkill + 4) / 28.;
	return weaponAttack * skillFactor - weaponAttack;
}

uint16_t Player::getAttackSkill(const std::shared_ptr<Item> &item) const {
	if (!item) {
		return getSkillLevel(SKILL_FIST);
	}

	int32_t attackSkill;

	const WeaponType_t &weaponType = item->getWeaponType();
	switch (weaponType) {
		case WEAPON_FIST: {
			attackSkill = getSkillLevel(SKILL_FIST);
			break;
		}
		case WEAPON_SWORD: {
			attackSkill = getSkillLevel(SKILL_SWORD);
			break;
		}

		case WEAPON_CLUB: {
			attackSkill = getSkillLevel(SKILL_CLUB);
			break;
		}

		case WEAPON_AXE: {
			attackSkill = getSkillLevel(SKILL_AXE);
			break;
		}

		case WEAPON_MISSILE:
		case WEAPON_DISTANCE: {
			attackSkill = getSkillLevel(SKILL_DISTANCE);
			break;
		}

		default: {
			attackSkill = 0;
			break;
		}
	}

	// Correct calculation of getWeaponSkill function (getMaxWeaponDamage)
	const double skillFactor = (attackSkill + 4) / 28.;
	const auto weaponAttack = item->getAttack();
	return weaponAttack * skillFactor - weaponAttack;
}

uint8_t Player::getWeaponSkillId(const std::shared_ptr<Item> &item) const {
	uint8_t skillId;
	const WeaponType_t &weaponType = item->getWeaponType();
	switch (weaponType) {
		case WEAPON_SWORD: {
			skillId = 8;
			break;
		}

		case WEAPON_CLUB: {
			skillId = 9;
			break;
		}

		case WEAPON_AXE: {
			skillId = 10;
			break;
		}

		default: {
			skillId = 11;
			break;
		}
	}

	return skillId;
}

uint16_t Player::calculateFlatDamageHealing() const {
	return FlatDamageHealing::calculateBase(level);
}

FlatDamageHealing::Stats Player::getFlatDamageHealingStats() const {
	return FlatDamageHealing::calculate(level, m_wheelPlayer.getStat(WheelStat_t::DAMAGE));
}

uint16_t Player::attackTotal(uint16_t flatBonus, uint16_t equipment, uint16_t skill) const {
	double fightFactor = 0;
	switch (fightMode) {
		case FIGHTMODE_ATTACK: {
			fightFactor = 1.2f * equipment;
			break;
		}

		case FIGHTMODE_BALANCED: {
			fightFactor = 1.0f * equipment;
			break;
		}

		case FIGHTMODE_DEFENSE: {
			fightFactor = 0.6f * equipment;
			break;
		}

		default: {
			fightFactor = 1.0f * equipment;
			break;
		}
	}

	fightFactor = std::floor(fightFactor);

	const double skillFactor = (skill + 4) / 28.;

	return flatBonus + (fightFactor * skillFactor);
}

uint16_t Player::attackRawTotal(uint16_t flatBonus, uint16_t equipment, uint16_t skill) const {
	const double skillFactor = (skill + 4) / 28.;
	return flatBonus + (equipment * skillFactor);
}

int32_t Player::getArmor() const {
	int32_t armor = 0;

	static constexpr std::array<Slots_t, 7> armorSlots = { CONST_SLOT_HEAD, CONST_SLOT_NECKLACE, CONST_SLOT_ARMOR, CONST_SLOT_LEGS, CONST_SLOT_FEET, CONST_SLOT_RING, CONST_SLOT_AMMO };
	for (const Slots_t &slot : armorSlots) {
		const auto &inventoryItem = inventory[slot];
		if (inventoryItem) {
			armor += inventoryItem->getArmor();
		}
	}
	return armor * static_cast<int32_t>(vocation->armorMultiplier);
}

int32_t Player::getMantra() const {
	int32_t mantra = 0;

	static constexpr std::array<Slots_t, 7> mantraSlots = {
		CONST_SLOT_HEAD,
		CONST_SLOT_NECKLACE,
		CONST_SLOT_ARMOR,
		CONST_SLOT_LEGS,
		CONST_SLOT_FEET,
		CONST_SLOT_RING,
		CONST_SLOT_AMMO
	};

	for (const Slots_t slot : mantraSlots) {
		const auto &inventoryItem = inventory[slot];
		if (inventoryItem) {
			mantra += inventoryItem->getMantra();
		}
	}

	return mantra;
}

int32_t Player::getEffectiveMantra() const {
	const int32_t equippedMantra = std::max(getMantra(), 0);
	const int32_t sharedMantra = getParty() ? std::max(getBuff(BUFF_MANTRA) - 100, 0) : 0;
	return equippedMantra + sharedMantra;
}

void Player::updatePartyMantra() const {
	if (getPlayerVocationEnum() == VOCATION_MONK_CIP) {
		if (const auto &party = getParty()) {
			party->updateMantraHolder();
		}
	}
}

void Player::getShieldAndWeapon(std::shared_ptr<Item> &shield, std::shared_ptr<Item> &weapon) const {
	shield = nullptr;
	weapon = nullptr;

	for (uint32_t slot = CONST_SLOT_RIGHT; slot <= CONST_SLOT_LEFT; slot++) {
		const auto &item = inventory[slot];
		if (!item) {
			continue;
		}

		switch (item->getWeaponType()) {
			case WEAPON_NONE:
				break;

			case WEAPON_SHIELD: {
				if (!shield || (shield && item->getDefense() > shield->getDefense())) {
					shield = item;
				}
				break;
			}

			default: { // weapons that are not shields
				weapon = item;
				break;
			}
		}
	}
}

float Player::getMitigation() const {
	return wheel().calculateMitigation();
}

double Player::getCombatTacticsMitigation() const {
	// 15.25 removed the combat modes and rewrote mitigation without them. Those clients are kept in
	// offensive mode for the always-on attack bonus, which must not carry the old offensive mitigation penalty.
	if (m_tacticsWithoutFightMode) {
		return 1.0;
	}

	double fightFactor = 1.0;
	switch (fightMode) {
		case FIGHTMODE_ATTACK: {
			fightFactor = 0.8f;
			break;
		}
		case FIGHTMODE_BALANCED: {
			fightFactor = 1.0f;
			break;
		}
		case FIGHTMODE_DEFENSE: {
			fightFactor = 1.2f;
			break;
		}
		default:
			break;
	}

	return fightFactor;
}

int32_t Player::getDefense(bool sendToClient /* = false*/) const {
	int32_t defenseSkill = getSkillLevel(SKILL_FIST);
	int32_t defenseValue = 7;
	std::shared_ptr<Item> weapon;
	std::shared_ptr<Item> shield;
	getShieldAndWeapon(shield, weapon);

	if (weapon) {
		defenseValue = weapon->getDefense() + weapon->getExtraDefense();
		defenseSkill = getWeaponSkill(weapon);
	}

	if (shield) {
		defenseValue = (weapon != nullptr)
			? shield->getDefense() + weapon->getExtraDefense()
			: shield->getDefense();
		defenseSkill = getSkillLevel(SKILL_SHIELD);
	}

	defenseValue += weaponProficiency().getStat(WeaponProficiencyBonus_t::DEFENSE_BONUS);
	defenseValue += weaponProficiency().getStat(WeaponProficiencyBonus_t::WEAPON_SHIELD_MODIFIER);

	if (defenseSkill == 0) {
		switch (fightMode) {
			case FIGHTMODE_ATTACK:
			case FIGHTMODE_BALANCED:
				return 1;
			case FIGHTMODE_DEFENSE:
				return 2;
		}
	}

	auto defenseScalingFactor = shield ? 0.16f : (weapon && weapon->getDefense() > 0 ? 0.146f : 0.15f);

	return ((defenseSkill / 4.0 + 2.23) * defenseValue * getDefenseFactor(sendToClient) * defenseScalingFactor) * vocation->defenseMultiplier;
}

uint16_t Player::getDefenseEquipment() const {
	uint16_t defenseValue = 6;
	std::shared_ptr<Item> weapon;
	std::shared_ptr<Item> shield;
	getShieldAndWeapon(shield, weapon);

	if (weapon) {
		defenseValue = weapon->getDefense() + weapon->getExtraDefense();
	}

	if (shield) {
		defenseValue = weapon != nullptr ? shield->getDefense() + weapon->getExtraDefense() : shield->getDefense();
	}

	defenseValue += weaponProficiency().getStat(WeaponProficiencyBonus_t::DEFENSE_BONUS);
	defenseValue += weaponProficiency().getStat(WeaponProficiencyBonus_t::WEAPON_SHIELD_MODIFIER);

	return defenseValue;
}

float Player::getAttackFactor() const {
	switch (fightMode) {
		case FIGHTMODE_ATTACK:
			return 1.0f;
		case FIGHTMODE_BALANCED:
			return 0.75f;
		case FIGHTMODE_DEFENSE:
			return 0.5f;
		default:
			return 1.0f;
	}
}

float Player::getDefenseFactor(bool sendToClient /* = false*/) const {
	switch (fightMode) {
		case FIGHTMODE_ATTACK:
			if (sendToClient) {
				return 0.5f;
			}

			return (OTSYS_TIME() - lastAttack) < getAttackSpeed() ? 0.5f : 1.0f;
		case FIGHTMODE_BALANCED:
			if (sendToClient) {
				return 0.75f;
			}

			return (OTSYS_TIME() - lastAttack) < getAttackSpeed() ? 0.75f : 1.0f;
		case FIGHTMODE_DEFENSE:
			return 1.0f;
		default:
			return 1.0f;
	}
}

std::vector<double> Player::getDamageAccuracy(const ItemType &it) const {
	std::vector<double> accuracy = {};
	const auto distanceValue = getSkillLevel(SKILL_DISTANCE);
	if (it.ammoType == AMMO_BOLT || it.ammoType == AMMO_ARROW) {
		accuracy.push_back(std::min<double>(90, (1.20f * (distanceValue + 1))));
		accuracy.push_back(std::min<double>(90, (3.20f * distanceValue)));
		accuracy.push_back(std::min<double>(90, (2.00f * distanceValue)));
		accuracy.push_back(std::min<double>(90, (1.55f * distanceValue)));
		accuracy.push_back(std::min<double>(90, (1.20f * (distanceValue + 1))));
		accuracy.push_back(std::min<double>(90, distanceValue));
	} else {
		accuracy.push_back(std::min<double>(75, distanceValue + 1));
		accuracy.push_back(std::min<double>(75, 2.40f * (distanceValue + 8)));
		accuracy.push_back(std::min<double>(75, 1.55f * (distanceValue + 6)));
		accuracy.push_back(std::min<double>(75, 1.25f * (distanceValue + 3)));
		accuracy.push_back(std::min<double>(75, distanceValue + 1));
		accuracy.push_back(std::min<double>(75, 0.80f * (distanceValue + 3)));
		accuracy.push_back(std::min<double>(75, 0.70f * (distanceValue + 2)));
	}

	return accuracy;
}

void Player::setLastWalkthroughAttempt(int64_t walkthroughAttempt) {
	lastWalkthroughAttempt = walkthroughAttempt;
}

void Player::setLastWalkthroughPosition(Position walkthroughPosition) {
	lastWalkthroughPosition = walkthroughPosition;
}

std::shared_ptr<Inbox> Player::getInbox() const {
	return inbox;
}

std::unordered_set<PlayerIcon> Player::getClientIcons() {
	std::unordered_set<PlayerIcon> icons;

	for (const auto &condition : conditions) {
		if (!isSuppress(condition->getType(), false)) {
			auto conditionIcons = condition->getIcons();
			icons.insert(conditionIcons.begin(), conditionIcons.end());
			if (icons.size() == 9) {
				return icons;
			}
		}
	}

	if (pzLocked && icons.size() < 9) {
		icons.insert(PlayerIcon::RedSwords);
	}

	const auto &tile = getTile();
	if (tile && tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
		if (icons.size() < 9) {
			icons.insert(PlayerIcon::Pigeon);
		}
		client->sendRestingStatus(1);

		icons.erase(PlayerIcon::Swords);
	} else {
		client->sendRestingStatus(0);
	}

	return icons;
}

const std::unordered_set<std::shared_ptr<MonsterType>> &Player::getCyclopediaMonsterTrackerSet(bool isBoss) const {
	return isBoss ? m_bosstiaryMonsterTracker : m_bestiaryMonsterTracker;
}

void Player::addMonsterToCyclopediaTrackerList(const std::shared_ptr<MonsterType> &mtype, bool isBoss, bool reloadClient /* = false */) {
	if (!client) {
		return;
	}

	const uint16_t raceId = mtype ? mtype->info.raceid : 0;
	auto &tracker = isBoss ? m_bosstiaryMonsterTracker : m_bestiaryMonsterTracker;
	if (tracker.size() < static_cast<size_t>(std::numeric_limits<uint8_t>::max()) && tracker.emplace(mtype).second) {
		if (reloadClient && raceId != 0) {
			if (isBoss) {
				client->parseSendBosstiary();
			} else {
				client->sendBestiaryEntryChanged(raceId);
			}
		}

		client->refreshCyclopediaMonsterTracker(tracker, isBoss);
	}
}

void Player::removeMonsterFromCyclopediaTrackerList(const std::shared_ptr<MonsterType> &mtype, bool isBoss, bool reloadClient /* = false */) {
	if (!client) {
		return;
	}

	const uint16_t raceId = mtype ? mtype->info.raceid : 0;
	auto &tracker = isBoss ? m_bosstiaryMonsterTracker : m_bestiaryMonsterTracker;

	if (tracker.erase(mtype) > 0) {
		if (reloadClient && raceId != 0) {
			if (isBoss) {
				client->parseSendBosstiary();
			} else {
				client->sendBestiaryEntryChanged(raceId);
			}
		}

		client->refreshCyclopediaMonsterTracker(tracker, isBoss);
	}
}

void Player::sendBestiaryEntryChanged(uint16_t raceid) const {
	if (client) {
		client->sendBestiaryEntryChanged(raceid);
	}
}

void Player::refreshCyclopediaMonsterTracker(const std::unordered_set<std::shared_ptr<MonsterType>> &trackerList, bool isBoss) const {
	if (client) {
		client->refreshCyclopediaMonsterTracker(trackerList, isBoss);
	}
}

bool Player::isBossOnBosstiaryTracker(const std::shared_ptr<MonsterType> &monsterType) const {
	return monsterType ? m_bosstiaryMonsterTracker.contains(monsterType) : false;
}

bool Player::isMonsterOnBestiaryTracker(const std::shared_ptr<MonsterType> &monsterType) const {
	return monsterType ? m_bestiaryMonsterTracker.contains(monsterType) : false;
}

std::shared_ptr<Vocation> Player::getVocation() const {
	return vocation;
}

OperatingSystem_t Player::getOperatingSystem() const {
	return operatingSystem;
}

void Player::setOperatingSystem(OperatingSystem_t clientos) {
	operatingSystem = clientos;
}

bool Player::isOldProtocol() const {
	return client && client->oldProtocol;
}

uint32_t Player::getProtocolVersion() const {
	if (!client) {
		return 0;
	}

	return client->getVersion();
}

std::shared_ptr<ProtocolGame> Player::getClient() const {
	return client;
}

bool Player::hasSecureMode() const {
	return secureMode;
}

void Player::setParty(std::shared_ptr<Party> newParty) {
	if (m_party == newParty) {
		return;
	}

	m_party = std::move(newParty);
	ExpertPvp::refreshAllVisibleSituationMarks();
}

std::shared_ptr<Party> Player::getParty() const {
	return m_party;
}

int32_t Player::getCleavePercent(bool useCharges) const {
	int32_t result = cleavePercent;
	for (const auto &item : getEquippedItems()) {
		const ItemType &it = Item::items[item->getID()];
		if (!it.abilities) {
			continue;
		}

		const int32_t &cleave_percent = it.abilities->cleavePercent;
		if (cleave_percent != 0) {
			result += cleave_percent;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::updateInventoryWeight() {
	if (hasFlag(PlayerFlags_t::HasInfiniteCapacity)) {
		return;
	}

	inventoryWeight = 0;
	for (int i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (item) {
			inventoryWeight += item->getWeight();
		}
	}
}

phmap::flat_hash_map<uint8_t, std::shared_ptr<Item>> Player::getAllSlotItems() const {
	phmap::flat_hash_map<uint8_t, std::shared_ptr<Item>> itemMap;
	for (uint8_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		itemMap[i] = item;
	}

	return itemMap;
}

uint16_t Player::getLoyaltySkill(skills_t skill) const {
	uint16_t level = getBaseSkill(skill);
	absl::uint128 currReqTries = vocation->getReqSkillTries(skill, level);
	absl::uint128 nextReqTries = vocation->getReqSkillTries(skill, level + 1);
	if (currReqTries >= nextReqTries) {
		// player has reached max skill
		return skills[skill].level;
	}

	absl::uint128 tries = skills[skill].tries;
	const absl::uint128 totalTries = vocation->getTotalSkillTries(skill, skills[skill].level) + tries;
	absl::uint128 loyaltyTries = (totalTries * getLoyaltyBonus()) / 100;
	while ((tries + loyaltyTries) >= nextReqTries) {
		loyaltyTries -= nextReqTries - tries;
		level++;
		tries = 0;

		currReqTries = nextReqTries;
		nextReqTries = vocation->getReqSkillTries(skill, level + 1);
		if (currReqTries >= nextReqTries) {
			loyaltyTries = 0;
			break;
		}
	}
	return level;
}

uint16_t Player::getBaseSkill(uint8_t skill) const {
	return skills[skill].level;
}

double_t Player::getSkillPercent(skills_t skill) const {
	return skills[skill].percent;
}

bool Player::getAddAttackSkill() const {
	return addAttackSkillPoint;
}

BlockType_t Player::getLastAttackBlockType() const {
	return lastAttackBlockType;
}

uint64_t Player::getLastConditionTime(ConditionType_t type) const {
	if (!lastConditionTime.contains(static_cast<uint8_t>(type))) {
		return 0;
	}
	return lastConditionTime.at(static_cast<uint8_t>(type));
}

void Player::updateLastConditionTime(ConditionType_t type) {
	lastConditionTime[static_cast<uint8_t>(type)] = OTSYS_TIME();
}

bool Player::checkLastConditionTimeWithin(ConditionType_t type, uint32_t interval) const {
	if (!lastConditionTime.contains(static_cast<uint8_t>(type))) {
		return false;
	}
	const auto last = lastConditionTime.at(static_cast<uint8_t>(type));
	return last > 0 && ((OTSYS_TIME() - last) < interval);
}

uint64_t Player::getLastAttack() const {
	return lastAttack;
}

bool Player::checkLastAttackWithin(uint32_t interval) const {
	return lastAttack > 0 && ((OTSYS_TIME() - lastAttack) < interval);
}

void Player::updateLastAttack() {
	if (lastAttack == 0) {
		lastAttack = OTSYS_TIME() - getAttackSpeed() - 1;
		return;
	}
	lastAttack = OTSYS_TIME();
}

bool Player::checkLastManaBufferSurchargeWithin(uint32_t interval) const {
	return lastManaBufferSurcharge > 0 && ((OTSYS_TIME() - lastManaBufferSurcharge) < interval);
}

void Player::updateLastManaBufferSurcharge() {
	lastManaBufferSurcharge = OTSYS_TIME();
}

uint64_t Player::getLastAggressiveAction() const {
	return lastAggressiveAction;
}

bool Player::checkLastAggressiveActionWithin(uint32_t interval) const {
	return lastAggressiveAction > 0 && ((OTSYS_TIME() - lastAggressiveAction) < interval);
}

void Player::updateLastAggressiveAction() {
	lastAggressiveAction = OTSYS_TIME();
}

/**
 * @brief Apply online skill tries after script adjustments and notify each level gained.
 */
void Player::addSkillAdvance(skills_t skill, uint64_t count) {
	uint64_t currReqTries = vocation->getReqSkillTries(skill, skills[skill].level);
	uint64_t nextReqTries = vocation->getReqSkillTries(skill, skills[skill].level + 1);
	if (currReqTries >= nextReqTries) {
		// player has reached max skill
		return;
	}

	g_events().eventPlayerOnGainSkillTries(static_self_cast<Player>(), skill, count);
	g_callbacks().executeCallback(EventCallback_t::playerOnGainSkillTries, getPlayer(), std::ref(skill), std::ref(count));
	if (count == 0) {
		return;
	}

	bool sendUpdateSkills = false;
	while ((skills[skill].tries + count) >= nextReqTries) {
		count -= nextReqTries - skills[skill].tries;
		skills[skill].level++;
		skills[skill].tries = 0;
		skills[skill].percent = 0;

		std::ostringstream ss;
		ss << "You advanced to " << getSkillName(skill) << " level " << skills[skill].level << '.';
		sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
		if (skill == SKILL_LEVEL) {
			sendTakeScreenshot(SCREENSHOT_TYPE_LEVELUP);
		} else {
			sendSkillAdvance(skill, skills[skill].level);
		}

		g_creatureEvents().playerAdvance(static_self_cast<Player>(), skill, (skills[skill].level - 1), skills[skill].level);

		sendUpdateSkills = true;
		currReqTries = nextReqTries;
		nextReqTries = vocation->getReqSkillTries(skill, skills[skill].level + 1);
		if (currReqTries >= nextReqTries) {
			count = 0;
			break;
		}
	}

	skills[skill].tries += count;

	double_t newPercent;
	if (nextReqTries > currReqTries) {
		newPercent = Player::getPercentLevel(skills[skill].tries, nextReqTries);
	} else {
		newPercent = 0;
	}

	if (skills[skill].percent != newPercent) {
		skills[skill].percent = newPercent;
		sendUpdateSkills = true;
	}

	if (sendUpdateSkills) {
		sendSkills();
		sendStats();
	}
}

void Player::setVarStats(stats_t stat, int32_t modifier) {
	varStats[stat] += modifier;

	switch (stat) {
		case STAT_MAXHITPOINTS: {
			if (getHealth() > getMaxHealth()) {
				Creature::changeHealth(getMaxHealth() - getHealth());
			} else {
				g_game().addCreatureHealth(static_self_cast<Player>());
			}
			break;
		}

		case STAT_MAXMANAPOINTS: {
			if (getMana() > getMaxMana()) {
				Creature::changeMana(getMaxMana() - getMana());
			} else {
				g_game().addPlayerMana(static_self_cast<Player>());
			}
			break;
		}

		default: {
			break;
		}
	}
}

int32_t Player::getDefaultStats(stats_t stat) const {
	switch (stat) {
		case STAT_MAXHITPOINTS:
			return healthMax;
		case STAT_MAXMANAPOINTS:
			return manaMax;
		case STAT_MAGICPOINTS:
			return getBaseMagicLevel();
		default:
			return 0;
	}
}

void Player::addContainer(uint8_t cid, const std::shared_ptr<Container> &container) {
	if (cid > 0xF) {
		return;
	}

	if (!container) {
		return;
	}

	const auto it = openContainers.find(cid);
	if (it != openContainers.end()) {
		OpenContainer &openContainer = it->second;
		openContainer.container = container;
		openContainer.index = 0;
	} else {
		OpenContainer openContainer;
		openContainer.container = container;
		openContainer.index = 0;
		openContainers[cid] = openContainer;
	}
}

void Player::closeContainer(uint8_t cid) {
	const auto it = openContainers.find(cid);
	if (it == openContainers.end()) {
		return;
	}

	const OpenContainer &openContainer = it->second;
	const auto &container = openContainer.container;

	if (container && container->isAnyKindOfRewardChest() && !hasOtherRewardContainerOpen(container)) {
		removeEmptyRewards();
	}
	openContainers.erase(it);
}

void Player::removeEmptyRewards() {
	std::erase_if(rewardMap, [this](const auto &rewardBag) {
		auto [id, reward] = rewardBag;
		if (reward->empty()) {
			getRewardChest()->removeItem(reward);
			return true;
		}
		return false;
	});
}

bool Player::hasOtherRewardContainerOpen(const std::shared_ptr<Container> &container) const {
	return std::ranges::any_of(openContainers.begin(), openContainers.end(), [container](const auto &containerPair) {
		return containerPair.second.container != container && containerPair.second.container->isAnyKindOfRewardContainer();
	});
}

void Player::setContainerIndex(uint8_t cid, uint16_t index) {
	const auto it = openContainers.find(cid);
	if (it == openContainers.end()) {
		return;
	}
	it->second.index = index;
}

std::shared_ptr<Container> Player::getContainerByID(uint8_t cid) {
	const auto it = openContainers.find(cid);
	if (it == openContainers.end()) {
		return nullptr;
	}
	return it->second.container;
}

int8_t Player::getContainerID(const std::shared_ptr<Container> &container) const {
	for (const auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container == container) {
			return containerId;
		}
	}
	return -1;
}

uint16_t Player::getContainerIndex(uint8_t cid) const {
	const auto it = openContainers.find(cid);
	if (it == openContainers.end()) {
		return 0;
	}
	return it->second.index;
}

bool Player::canOpenCorpse(uint32_t ownerId) const {
	return getID() == ownerId || (m_party && m_party->canOpenCorpse(ownerId));
}

uint16_t Player::getLookCorpse() const {
	if (sex == PLAYERSEX_FEMALE) {
		return ITEM_FEMALE_CORPSE;
	}
	return ITEM_MALE_CORPSE;
}

void Player::addStorageValue(uint32_t key, int32_t value, bool isLogin) {
	m_storage.add(key, value, isLogin);
}

int32_t Player::getStorageValue(uint32_t key) const {
	return m_storage.get(key);
}

std::shared_ptr<KV> Player::kv() const {
	return g_kv().scoped("player")->scoped(fmt::format("{}", getGUID()));
}

bool Player::canSee(const Position &pos) {
	if (!client) {
		return false;
	}
	return client->canSee(pos);
}

bool Player::canSeeCreature(const std::shared_ptr<Creature> &creature) const {
	if (creature.get() == this) {
		return true;
	}

	if (creature->isInGhostMode() && !group->access) {
		return false;
	}

	if (!creature->getPlayer() && !canSeeInvisibility() && creature->isInvisible()) {
		return false;
	}
	return true;
}

bool Player::canWalkthrough(const std::shared_ptr<Creature> &creature) {
	if (group->access || creature->isInGhostMode()) {
		return true;
	}

	const auto &player = creature->getPlayer();
	const auto &monster = creature->getMonster();
	const auto &npc = creature->getNpc();
	bool noPvpThroughAtSummon = false;
	// Allow players to walk through summons in no pvp worlds
	if (g_game().getWorldType() == WORLD_TYPE_NO_PVP) {
		const auto &monsterMaster = monster ? monster->getMaster() : nullptr;
		const auto &monsterMasterPlayer = monsterMaster ? monsterMaster->getPlayer() : nullptr;
		if (monsterMasterPlayer) {
			noPvpThroughAtSummon = true;
		}
	}

	if (monster && (monster->isFamiliar() || noPvpThroughAtSummon)) {
		return true;
	}

	if (player) {
		const auto &playerTile = player->getTile();
		const bool legacyWalkthroughZone = playerTile && (playerTile->hasFlag(TILESTATE_NOPVPZONE) || playerTile->hasFlag(TILESTATE_PROTECTIONZONE) || player->getLevel() <= static_cast<uint32_t>(g_configManager().getNumber(PROTECTION_LEVEL)) || g_game().getWorldType() == WORLD_TYPE_NO_PVP);
		if (!playerTile) {
			return false;
		}

		if (!legacyWalkthroughZone && ExpertPvp::isEnabled()) {
			const auto relation = ExpertPvp::classifyRelation(player, getPlayer());
			const auto decision = ExpertPvp::canWalkThrough(relation.facts);
			if (decision.handled) {
				return decision.canWalkThrough;
			}
		}

		if (!legacyWalkthroughZone) {
			return false;
		}

		const auto &playerTileGround = playerTile->getGround();
		if (!playerTileGround || !playerTileGround->hasWalkStack()) {
			return false;
		}

		const auto &thisPlayer = getPlayer();
		if ((OTSYS_TIME() - lastWalkthroughAttempt) > 2000) {
			thisPlayer->setLastWalkthroughAttempt(OTSYS_TIME());
			return false;
		}

		if (creature->getPosition() != lastWalkthroughPosition) {
			thisPlayer->setLastWalkthroughPosition(creature->getPosition());
			return false;
		}

		thisPlayer->setLastWalkthroughPosition(creature->getPosition());
		return true;
	} else if (npc) {
		const auto &tile = npc->getTile();
		const auto &house = tile ? tile->getHouse() : nullptr;
		return (house != nullptr);
	}

	return false;
}

bool Player::canWalkthroughEx(const std::shared_ptr<Creature> &creature) const {
	if (group->access) {
		return true;
	}

	const auto &monster = creature->getMonster();
	if (monster) {
		if (!monster->isFamiliar()) {
			return false;
		}
		return true;
	}

	const auto &player = creature->getPlayer();
	const auto &npc = creature->getNpc();
	if (player) {
		const auto &playerTile = player->getTile();
		const bool legacyWalkthroughZone = playerTile && (playerTile->hasFlag(TILESTATE_NOPVPZONE) || playerTile->hasFlag(TILESTATE_PROTECTIONZONE) || player->getLevel() <= static_cast<uint32_t>(g_configManager().getNumber(PROTECTION_LEVEL)) || g_game().getWorldType() == WORLD_TYPE_NO_PVP);
		if (playerTile && !legacyWalkthroughZone && ExpertPvp::isEnabled()) {
			const auto relation = ExpertPvp::classifyRelation(player, getPlayer());
			const auto decision = ExpertPvp::canWalkThrough(relation.facts);
			if (decision.handled) {
				return decision.canWalkThrough;
			}
		}

		return legacyWalkthroughZone;
	} else if (npc) {
		const auto &tile = npc->getTile();
		const auto &houseTile = std::dynamic_pointer_cast<HouseTile>(tile);
		return (houseTile != nullptr);
	} else {
		return false;
	}
}

RaceType_t Player::getRace() const {
	return RACE_BLOOD;
}

uint64_t Player::getMoney() const {
	uint64_t moneyCount = 0;

	auto countMoneyInContainer = [&moneyCount](const auto &self, const std::shared_ptr<Container> &container) -> void {
		for (const auto &item : container->getItemList()) {
			if (const auto &tmpContainer = item->getContainer()) {
				self(self, tmpContainer);
			} else {
				moneyCount += item->getWorth();
			}
		}
	};

	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		if (const auto &container = item->getContainer()) {
			countMoneyInContainer(countMoneyInContainer, container);
		} else {
			moneyCount += item->getWorth();
		}
	}

	return moneyCount;
}

std::pair<uint64_t, uint64_t> Player::getForgeSliversAndCores() const {
	uint64_t sliverCount = 0;
	uint64_t coreCount = 0;

	// Check items from inventory
	for (const auto &item : getAllInventoryItems()) {
		if (!item) {
			continue;
		}

		sliverCount += item->getForgeSlivers();
		coreCount += item->getForgeCores();
	}

	// Check items from stash
	for (const auto &stashToSend = getStashItems();
	     const auto &[itemId, itemCount] : stashToSend) {
		if (itemId == ITEM_FORGE_SLIVER) {
			sliverCount += itemCount;
		}
		if (itemId == ITEM_FORGE_CORE) {
			coreCount += itemCount;
		}
	}

	return std::make_pair(sliverCount, coreCount);
}

void Player::onReceiveMail() {
	if (isNearDepotBox()) {
		sendTextMessage(MESSAGE_EVENT_ADVANCE, "New mail has arrived.");
	}
}

std::shared_ptr<Container> Player::refreshManagedContainer(ObjectCategory_t category, const std::shared_ptr<Container> &container, bool isLootContainer, bool loading /* = false*/) {
	std::shared_ptr<Container> previousContainer = nullptr;
	const auto toSetAttribute = isLootContainer ? ItemAttribute_t::QUICKLOOTCONTAINER : ItemAttribute_t::OBTAINCONTAINER;
	if (auto it = m_managedContainers.find(category); it != m_managedContainers.end() && !loading) {
		previousContainer = isLootContainer ? it->second.first : it->second.second;
		if (previousContainer) {
			auto flags = previousContainer->getAttribute<uint32_t>(toSetAttribute);
			flags &= ~(1 << category);
			if (flags == 0) {
				previousContainer->removeAttribute(toSetAttribute);
			} else {
				previousContainer->setAttribute(toSetAttribute, flags);
			}
		}

		if (isLootContainer) {
			it->second.first = nullptr;
		} else {
			it->second.second = nullptr;
		}

		if (!it->second.first && !it->second.second) {
			m_managedContainers.erase(it);
		}
	}

	if (container) {
		previousContainer = container;
		if (m_managedContainers.contains(category)) {
			if (isLootContainer) {
				m_managedContainers[category].first = container;
			} else {
				m_managedContainers[category].second = container;
			}
		} else {
			std::pair<std::shared_ptr<Container>, std::shared_ptr<Container>> newPair;
			if (isLootContainer) {
				newPair.first = container;
				newPair.second = nullptr;
			} else {
				newPair.first = nullptr;
				newPair.second = container;
			}
			m_managedContainers[category] = newPair;
		}

		if (!loading) {
			const auto flags = container->getAttribute<uint32_t>(toSetAttribute);
			const auto sendAttribute = flags | (1 << category);
			container->setAttribute(toSetAttribute, sendAttribute);
		}
	}

	return previousContainer;
}

std::shared_ptr<Container> Player::getManagedContainer(ObjectCategory_t category, bool isLootContainer) const {
	if (category != OBJECTCATEGORY_DEFAULT && !isPremium()) {
		category = OBJECTCATEGORY_DEFAULT;
	}

	const auto it = m_managedContainers.find(category);
	std::shared_ptr<Container> container = nullptr;
	if (it != m_managedContainers.end()) {
		container = isLootContainer ? it->second.first : it->second.second;
	}

	if (!container && category != OBJECTCATEGORY_DEFAULT) {
		// firstly, fallback to default
		container = getManagedContainer(OBJECTCATEGORY_DEFAULT, isLootContainer);
	}

	return container;
}

void Player::checkLootContainers(const std::shared_ptr<Container> &container) {
	if (!container) {
		return;
	}

	bool shouldSend = false;
	for (auto it = m_managedContainers.begin(); it != m_managedContainers.end();) {
		auto &lootContainer = it->second.first;
		auto &obtainContainer = it->second.second;
		bool removeLoot = false;
		bool removeObtain = false;
		if (lootContainer && (container == lootContainer || container->isHoldingItem(lootContainer))) {
			removeLoot = true;
			shouldSend = true;
			lootContainer->removeAttribute(ItemAttribute_t::QUICKLOOTCONTAINER);
		}

		if (obtainContainer && (container == obtainContainer || container->isHoldingItem(obtainContainer))) {
			removeObtain = true;
			shouldSend = true;
			obtainContainer->removeAttribute(ItemAttribute_t::OBTAINCONTAINER);
		}

		if (removeLoot) {
			lootContainer.reset();
		}

		if (removeObtain) {
			obtainContainer.reset();
		}

		if (!lootContainer && !obtainContainer) {
			it = m_managedContainers.erase(it);
		} else {
			++it;
		}
	}

	if (shouldSend) {
		sendLootContainers();
	}
}

void Player::setMainBackpackUnassigned(const std::shared_ptr<Container> &container) {
	if (!container) {
		return;
	}

	// Update containers
	bool toSendInventoryUpdate = false;
	for (const bool isLootContainer : { true, false }) {
		const auto &managedContainer = getManagedContainer(OBJECTCATEGORY_DEFAULT, isLootContainer);
		if (!managedContainer) {
			refreshManagedContainer(OBJECTCATEGORY_DEFAULT, container, isLootContainer);
			toSendInventoryUpdate = true;
		}
	}

	if (toSendInventoryUpdate) {
		sendInventoryItem(CONST_SLOT_BACKPACK, container);
		sendLootContainers();
	}
}

bool Player::updateKillTracker(const std::shared_ptr<Container> &corpse, const std::string &playerName, const Outfit_t &creatureOutfit) const {
	if (client) {
		client->sendKillTrackerUpdate(corpse, playerName, creatureOutfit);
		return true;
	}

	return false;
}

void Player::updatePartyTrackerAnalyzer(bool force) const {
	if (client && m_party) {
		client->updatePartyTrackerAnalyzer(m_party, force);
	}
}

void Player::sendLootStats(const std::shared_ptr<Item> &item, uint8_t count) {
	uint64_t value = 0;
	if (item->getID() == ITEM_GOLD_COIN || item->getID() == ITEM_PLATINUM_COIN || item->getID() == ITEM_CRYSTAL_COIN) {
		if (item->getID() == ITEM_PLATINUM_COIN) {
			value = count * 100;
		} else if (item->getID() == ITEM_CRYSTAL_COIN) {
			value = count * 10000;
		} else {
			value = count;
		}
	} else if (
		const auto &npc = g_game().getNpcByName("The Lootmonger")
	) {
		const auto &iType = Item::items.getItemType(item->getID());
		value = iType.sellPrice * count;
	}
	g_metrics().addCounter("player_loot", value, { { "player", getName() } });

	if (client) {
		client->sendLootStats(item, count);
	}

	if (m_party) {
		m_party->addPlayerLoot(getPlayer(), item);
	}
}

void Player::updateSupplyTracker(const std::shared_ptr<Item> &item) {
	const auto &iType = Item::items.getItemType(item->getID());
	const auto value = iType.buyPrice;
	g_metrics().addCounter("player_supply", value, { { "player", getName() } });

	if (client) {
		client->sendUpdateSupplyTracker(item);
	}

	if (m_party) {
		m_party->addPlayerSupply(getPlayer(), item);
	}

	g_callbacks().executeCallback(EventCallback_t::playerOnRemoveCount, getPlayer(), item);
}

void Player::updateImpactTracker(CombatType_t type, int32_t amount) const {
	if (client) {
		client->sendUpdateImpactTracker(type, amount);
	}
}

void Player::updateInputAnalyzer(CombatType_t type, int32_t amount, const std::string &target) const {
	if (client) {
		client->sendUpdateInputAnalyzer(type, amount, target);
	}
}

void Player::createLeaderTeamFinder(NetworkMessage &msg) const {
	if (client) {
		client->createLeaderTeamFinder(msg);
	}
}

void Player::sendLeaderTeamFinder(bool reset) const {
	if (client) {
		client->sendLeaderTeamFinder(reset);
	}
}

void Player::sendTeamFinderList() const {
	if (client) {
		client->sendTeamFinderList();
	}
}

void Player::sendCreatureHelpers(uint32_t creatureId, uint16_t helpers) const {
	if (client) {
		client->sendCreatureHelpers(creatureId, helpers);
	}
}

void Player::setItemCustomPrice(uint16_t itemId, uint64_t price) {
	itemPriceMap[itemId] = price;
}

uint32_t Player::getCharmPoints() const {
	return charmPoints;
}

void Player::setCharmPoints(uint32_t points) {
	charmPoints = points;
}

uint32_t Player::getMinorCharmEchoes() const {
	return minorCharmEchoes;
}

void Player::setMinorCharmEchoes(uint32_t points) {
	minorCharmEchoes = points;
}

uint32_t Player::getMaxCharmPoints() const {
	return maxCharmPoints;
}

void Player::setMaxCharmPoints(uint32_t points) {
	maxCharmPoints = points;
}

uint32_t Player::getMaxMinorCharmEchoes() const {
	return maxMinorCharmEchoes;
}

void Player::setMaxMinorCharmEchoes(uint32_t points) {
	maxMinorCharmEchoes = points;
}

uint8_t Player::getCharmTier(charmRune_t charmId) const {
	if (charmId == CHARM_NONE || charmId > charmsArray.size()) {
		return 0;
	}
	return charmsArray[charmId].tier;
}

void Player::setCharmTier(charmRune_t charmId, uint8_t newTier) {
	charmsArray[charmId].tier = newTier;
}

bool Player::hasCharmExpansion() const {
	return charmExpansion;
}

void Player::setCharmExpansion(bool onOff) {
	charmExpansion = onOff;
}

void Player::setUsedRunesBit(int32_t bit) {
	UsedRunesBit = bit;
}

int32_t Player::getUsedRunesBit() const {
	return UsedRunesBit;
}

void Player::setUnlockedRunesBit(int32_t bit) {
	UnlockedRunesBit = bit;
}

int32_t Player::getUnlockedRunesBit() const {
	return UnlockedRunesBit;
}

void Player::cleanseCondition(ConditionType_t type) {
	constexpr std::array hexes { CONDITION_LESSERHEX, CONDITION_INTENSEHEX, CONDITION_GREATERHEX };
	if (std::ranges::find(hexes, type) == hexes.end()) {
		removeCondition(type);
		setImmuneCleanse(type);
		return;
	}
	for (const auto hex : hexes) {
		removeCondition(hex);
		setImmuneCleanse(hex);
	}
}

void Player::setImmuneCleanse(ConditionType_t conditiontype) {
	if (conditiontype == CONDITION_FEARED) {
		setImmuneFear(11000);
	} else {
		for (auto &[type, time] : cleanseConditions) {
			if (type != conditiontype) {
				continue;
			}

			time = OTSYS_TIME() + 11000;
			return;
		}
		cleanseConditions.emplace_back(conditiontype, OTSYS_TIME() + 11000);
	}
}

bool Player::isImmuneCleanse(ConditionType_t conditiontype) const {
	const uint64_t timenow = OTSYS_TIME();
	if (conditiontype == CONDITION_FEARED) {
		return isImmuneFear();
	}

	for (const auto &[type, time] : cleanseConditions) {
		if (type != conditiontype || timenow > time) {
			continue;
		}

		return true;
	}

	return false;
}

void Player::setImmuneFear(uint32_t immuneTime /* = 10000 */) {
	m_fearCondition.first = CONDITION_FEARED;
	m_fearCondition.second = OTSYS_TIME() + immuneTime;
}

bool Player::isImmuneFear() const {
	const uint64_t timenow = OTSYS_TIME();
	return (m_fearCondition.first == CONDITION_FEARED) && (timenow <= m_fearCondition.second);
}

uint16_t Player::parseRacebyCharm(charmRune_t charmId, bool set /*= false*/, uint16_t newRaceid /*= 0*/) {
	uint16_t raceid = 0;
	switch (charmId) {
		case CHARM_WOUND:
		case CHARM_ENFLAME:
		case CHARM_POISON:
		case CHARM_FREEZE:
		case CHARM_ZAP:
		case CHARM_CURSE:
		case CHARM_CRIPPLE:
		case CHARM_PARRY:
		case CHARM_DODGE:
		case CHARM_ADRENALINE:
		case CHARM_NUMB:
		case CHARM_CLEANSE:
		case CHARM_BLESS:
		case CHARM_SCAVENGE:
		case CHARM_GUT:
		case CHARM_LOW:
		case CHARM_DIVINE:
		case CHARM_VAMP:
		case CHARM_VOID:
		case CHARM_SAVAGE:
		case CHARM_FATAL:
		case CHARM_VOIDINVERSION:
		case CHARM_CARNAGE:
		case CHARM_OVERPOWER:
		case CHARM_OVERFLUX:
			if (set) {
				charmsArray[charmId].raceId = newRaceid;
			} else {
				raceid = charmsArray[charmId].raceId;
			}
			break;
		default:
			raceid = 0;
			break;
	}
	return raceid;
}

bool Player::isNearDepotBox() const {
	const Position &pos = getPosition();
	for (int32_t cx = -1; cx <= 1; ++cx) {
		for (int32_t cy = -1; cy <= 1; ++cy) {
			const auto &posTile = g_game().map.getTile(static_cast<uint16_t>(pos.x + cx), static_cast<uint16_t>(pos.y + cy), pos.z);
			if (!posTile) {
				continue;
			}

			if (posTile->hasFlag(TILESTATE_DEPOT)) {
				return true;
			}
		}
	}
	return false;
}

std::shared_ptr<DepotChest> Player::getDepotChest(uint32_t depotId, bool autoCreate) {
	// Every caller that can reach a depot chest may change it, so the next save must persist the depot.
	depotStorageAccessed = true;
	const auto it = depotChests.find(depotId);
	if (it != depotChests.end()) {
		return it->second;
	}

	if (!autoCreate) {
		return nullptr;
	}

	std::shared_ptr<DepotChest> depotChest;
	if (depotId > 0 && depotId < 18) {
		depotChest = std::make_shared<DepotChest>(ITEM_DEPOT_NULL + depotId);
	} else if (depotId == 18) {
		depotChest = std::make_shared<DepotChest>(ITEM_DEPOT_XVIII);
	} else if (depotId == 19) {
		depotChest = std::make_shared<DepotChest>(ITEM_DEPOT_XIX);
	} else {
		depotChest = std::make_shared<DepotChest>(ITEM_DEPOT_XX);
	}

	depotChests[depotId] = depotChest;
	return depotChest;
}

std::shared_ptr<DepotLocker> Player::getDepotLocker(uint32_t depotId) {
	const auto it = depotLockerMap.find(depotId);
	if (it != depotLockerMap.end()) {
		inbox->setParent(it->second);
		for (uint32_t i = g_configManager().getNumber(DEPOT_BOXES); i > 0; i--) {
			if (const auto &depotBox = getDepotChest(i, false)) {
				depotBox->setParent(it->second->getItemByIndex(0)->getContainer());
			}
		}
		return it->second;
	}

	// We need to make room for stash on 12+ protocol versions and remove it for 10x.
	const bool createStash = !client->oldProtocol;

	auto depotLocker = std::make_shared<DepotLocker>(ITEM_LOCKER, createStash ? 4 : 3);
	depotLocker->setDepotId(depotId);
	const auto &marketItem = Item::CreateItem(ITEM_MARKET);
	depotLocker->internalAddThing(marketItem);
	depotLocker->internalAddThing(inbox);
	if (createStash) {
		const auto &stashPtr = Item::CreateItem(ITEM_STASH);
		depotLocker->internalAddThing(stashPtr);
	}
	const auto &depotChest = Item::CreateItemAsContainer(ITEM_DEPOT, static_cast<uint16_t>(g_configManager().getNumber(DEPOT_BOXES)));
	for (uint32_t i = g_configManager().getNumber(DEPOT_BOXES); i > 0; i--) {
		const auto &depotBox = getDepotChest(i, true);
		depotChest->internalAddThing(depotBox);
		depotBox->setParent(depotChest);
	}
	depotLocker->internalAddThing(depotChest);
	depotLockerMap[depotId] = depotLocker;
	return depotLocker;
}

std::shared_ptr<DepotLocker> Player::activateDepotLocker(uint32_t depotId) {
	if (!client) {
		activeDepotLocker.reset();
		return nullptr;
	}

	activeDepotLocker = getDepotLocker(depotId);
	return activeDepotLocker;
}

std::shared_ptr<RewardChest> Player::getRewardChest() {
	if (rewardChest != nullptr) {
		return rewardChest;
	}

	rewardChest = std::make_shared<RewardChest>(ITEM_REWARD_CHEST);
	return rewardChest;
}

std::shared_ptr<Reward> Player::getReward(const uint64_t rewardId, const bool autoCreate) {
	const auto it = rewardMap.find(rewardId);
	if (it != rewardMap.end()) {
		return it->second;
	}
	if (!autoCreate) {
		return nullptr;
	}

	auto reward = std::make_shared<Reward>();
	reward->setAttribute(ItemAttribute_t::DATE, rewardId);
	rewardMap[rewardId] = reward;
	g_game().internalAddItem(getRewardChest(), reward, INDEX_WHEREEVER, FLAG_NOLIMIT);

	return reward;
}

void Player::removeReward(uint64_t rewardId) {
	rewardMap.erase(rewardId);
}

void Player::getRewardList(std::vector<uint64_t> &rewards) const {
	rewards.reserve(rewardMap.size());
	for (const auto &[rewardId, snd] : rewardMap) {
		rewards.emplace_back(rewardId);
	}
}

std::vector<std::shared_ptr<Item>> Player::getRewardsFromContainer(const std::shared_ptr<Container> &container) const {
	std::vector<std::shared_ptr<Item>> rewardItemsVector;
	if (container) {
		for (const auto &item : container->getItems(false)) {
			if (item->getID() == ITEM_REWARD_CONTAINER) {
				const auto &items = getRewardsFromContainer(item->getContainer());
				rewardItemsVector.insert(rewardItemsVector.end(), items.begin(), items.end());
			} else {
				rewardItemsVector.emplace_back(item);
			}
		}
	}

	return rewardItemsVector;
}

void Player::sendCancelMessage(const std::string &msg) const {
	if (client) {
		client->sendTextMessage(TextMessage(MESSAGE_FAILURE, msg));
	}
}

void Player::sendCancelMessage(ReturnValue message) const {
	sendCancelMessage(getReturnMessage(message));
}

void Player::sendCancelTarget() const {
	if (client) {
		client->sendCancelTarget();
	}
}

void Player::sendCancelWalk() const {
	if (client) {
		client->sendCancelWalk();
	}
}

void Player::sendChangeSpeed(const std::shared_ptr<Creature> &creature, uint16_t newSpeed) const {
	if (client) {
		client->sendChangeSpeed(creature, newSpeed);
	}
}

void Player::sendCreatureHealth(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendCreatureHealth(creature);
	}
}

void Player::sendPartyCreatureUpdate(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendPartyCreatureUpdate(creature);
	}
}

void Player::sendPartyCreatureShield(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendPartyCreatureShield(creature);
	}
}

void Player::sendPartyCreatureSkull(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendPartyCreatureSkull(creature);
	}
}

void Player::sendPartyCreatureHealth(const std::shared_ptr<Creature> &creature, uint8_t healthPercent) const {
	if (client) {
		client->sendPartyCreatureHealth(creature, healthPercent);
	}
}

void Player::sendPartyPlayerMana(const std::shared_ptr<Player> &player, uint8_t manaPercent) const {
	if (client) {
		client->sendPartyPlayerMana(player, manaPercent);
	}
}

void Player::sendPartyCreatureShowStatus(const std::shared_ptr<Creature> &creature, bool showStatus) const {
	if (client) {
		client->sendPartyCreatureShowStatus(creature, showStatus);
	}
}

void Player::sendPartyPlayerVocation(const std::shared_ptr<Player> &player) const {
	if (client) {
		client->sendPartyPlayerVocation(player);
	}
}

void Player::sendPlayerVocation(const std::shared_ptr<Player> &player) const {
	if (client) {
		client->sendPlayerVocation(player);
	}
}

void Player::sendDistanceShoot(const Position &from, const Position &to, uint16_t type) const {
	sendDistanceShoot(from, to, type, SourceEffect_t::OWN);
}

void Player::sendDistanceShoot(const Position &from, const Position &to, uint16_t type, SourceEffect_t source) const {
	if (client) {
		client->sendDistanceShoot(from, to, type, source);
	}
}

void Player::sendHouseWindow(const std::shared_ptr<House> &house, uint32_t listId) const {
	if (!client) {
		return;
	}

	std::string text;
	if (house->getAccessList(listId, text)) {
		client->sendHouseWindow(windowTextId, text);
	}
}

void Player::sendCreatePrivateChannel(uint16_t channelId, const std::string &channelName) const {
	if (client) {
		client->sendCreatePrivateChannel(channelId, channelName);
	}
}

void Player::sendClosePrivate(uint16_t channelId) {
	if (channelId == CHANNEL_GUILD || channelId == CHANNEL_PARTY) {
		g_chat().removeUserFromChannel(getPlayer(), channelId);
	}

	if (client) {
		client->sendClosePrivate(channelId);
	}
}

void Player::sendIcons() {
	if (!client) {
		return;
	}

	// Iterates over the Bakragore icons to check if the player has any
	auto iconBakragore = IconBakragore::None;
	for (const auto &icon : magic_enum::enum_values<IconBakragore>()) {
		if (icon == IconBakragore::None) {
			continue;
		}

		const auto &condition = getCondition(CONDITION_BAKRAGORE, CONDITIONID_DEFAULT, magic_enum::enum_integer(icon));
		if (condition) {
			g_logger().debug("[{}] found active condition Bakragore with subId {}", __FUNCTION__, magic_enum::enum_integer(icon));
			iconBakragore = icon;
		}
	}

	// Remove the last icon so that Bakragore's is added
	auto iconSet = getClientIcons();
	if (iconSet.size() >= 9 && iconBakragore != IconBakragore::None) {
		std::vector<PlayerIcon> tempVector(iconSet.begin(), iconSet.end());
		tempVector.pop_back();
		iconSet = std::unordered_set<PlayerIcon>(tempVector.begin(), tempVector.end());
	}

	client->sendIcons(iconSet, iconBakragore);
}

void Player::sendIconBakragore(IconBakragore icon) const {
	if (client) {
		client->sendIconBakragore(icon);
	}
}

void Player::removeBakragoreIcons() {
	for (auto icon : magic_enum::enum_values<IconBakragore>()) {
		if (hasCondition(CONDITION_BAKRAGORE, enumToValue(icon))) {
			removeCondition(CONDITION_BAKRAGORE, CONDITIONID_DEFAULT, true);
		}
	}
}

void Player::removeBakragoreIcon(const IconBakragore icon) {
	// Each icon is its own condition, told apart by the sub id
	if (const auto condition = getCondition(CONDITION_BAKRAGORE, CONDITIONID_DEFAULT, enumToValue(icon))) {
		removeCondition(condition);
	}
}

void Player::sendClientCheck() const {
	if (client) {
		client->sendClientCheck();
	}
}

void Player::sendGameNews() const {
	if (client) {
		client->sendGameNews();
	}
}

void Player::sendMagicEffect(const Position &pos, uint16_t type) const {
	sendMagicEffect(pos, type, SourceEffect_t::OWN);
}

void Player::sendMagicEffect(const Position &pos, uint16_t type, SourceEffect_t source) const {
	if (client) {
		client->sendMagicEffect(pos, type, source);
	}
}

void Player::removeMagicEffect(const Position &pos, uint16_t type) const {
	if (client) {
		client->removeMagicEffect(pos, type);
	}
}

void Player::sendPing() {
	const int64_t timeNow = OTSYS_TIME();

	bool hasLostConnection = false;
	if ((timeNow - lastPing) >= 5000) {
		lastPing = timeNow;
		if (client) {
			client->sendPing();
		} else {
			hasLostConnection = true;
		}
	}

	const int64_t noPongTime = timeNow - lastPong;
	const auto &attackedCreature = getAttackedCreature();
	if ((hasLostConnection || noPongTime >= 10000) && attackedCreature) {
		setAttackedCreature(nullptr);
	}

	if (noPongTime >= 60000 && shouldForceLogout) {
		if (canLogout() && g_creatureEvents().playerLogout(static_self_cast<Player>())) {
			g_logger().info("Player {} has been kicked due to ping timeout. (has client: {})", getName(), client != nullptr);
			if (client) {
				client->logout(true, true);
			} else {
				g_game().removeCreature(static_self_cast<Player>(), true);
			}
		} else {
			shouldForceLogout = false;
		}
	}
}

void Player::sendPingBack() const {
	if (client) {
		client->sendPingBack();
	}
}

void Player::sendStats() {
	if (client) {
		client->sendStats();
		lastStatsTrainingTime = getOfflineTrainingTime() / 60 / 1000;
	}
}

void Player::sendBasicData() const {
	if (client) {
		client->sendBasicData();
	}
}

void Player::sendSpellDataModifications() const {
	if (client) {
		client->sendSpellDataModifications();
	}
}

void Player::sendBlessStatus() const {
	if (client) {
		client->sendBlessStatus();
	}
}

void Player::sendSkills() const {
	if (client) {
		client->sendSkills();
	}
}

void Player::sendTextMessage(MessageClasses mclass, const std::string &message) const {
	if (client) {
		client->sendTextMessage(TextMessage(mclass, message));
	}
}

void Player::sendTextMessage(const TextMessage &message) const {
	if (client) {
		client->sendTextMessage(message);
	}
}

void Player::sendReLoginWindow(uint8_t unfairFightReduction) const {
	if (client) {
		client->sendReLoginWindow(unfairFightReduction);
	}
}

void Player::sendTextWindow(const std::shared_ptr<Item> &item, uint16_t maxlen, bool canWrite) const {
	if (client) {
		client->sendTextWindow(windowTextId, item, maxlen, canWrite);
	}
}

void Player::sendToChannel(const std::shared_ptr<Creature> &creature, SpeakClasses type, const std::string &text, uint16_t channelId) const {
	if (client) {
		client->sendToChannel(creature, type, text, channelId);
	}
}

void Player::sendShop(const std::shared_ptr<Npc> &npc) const {
	if (client) {
		client->sendShop(npc);
	}
}

void Player::sendSaleItemList(const std::map<uint16_t, uint16_t> &inventoryMap) const {
	if (client && shopOwner) {
		client->sendSaleItemList(shopOwner->getShopItemVector(getGUID()), inventoryMap);
	}
}

bool Player::hasImbuingItem() const {
	return imbuingItem != nullptr;
}

void Player::setImbuingItem(const std::shared_ptr<Item> &item) {
	imbuingItem = item;
}

void Player::addBlessing(uint8_t index, uint8_t count) {
	if (blessings[index - 1] == 255) {
		return;
	}

	blessings[index - 1] += count;
}

void Player::removeBlessing(uint8_t index, uint8_t count) {
	if (blessings[index - 1] == 0) {
		return;
	}

	blessings[index - 1] -= count;
}

bool Player::hasBlessing(uint8_t index) const {
	return blessings[index - 1] != 0;
}

void Player::sendCloseShop() const {
	if (client) {
		client->sendCloseShop();
	}
}

void Player::sendMarketEnter() const {
	if (!client || !activeDepotLocker) {
		return;
	}

	client->sendMarketEnter();
}

void Player::sendMarketLeave() {
	inMarket = false;
	if (client) {
		client->sendMarketLeave();
	}
}

void Player::sendMarketBrowseItem(uint16_t itemId, const MarketOfferList &buyOffers, const MarketOfferList &sellOffers, uint8_t tier) const {
	if (client) {
		client->sendMarketBrowseItem(itemId, buyOffers, sellOffers, tier);
	}
}

void Player::sendMarketBrowseOwnOffers(const MarketOfferList &buyOffers, const MarketOfferList &sellOffers) const {
	if (client) {
		client->sendMarketBrowseOwnOffers(buyOffers, sellOffers);
	}
}

void Player::sendMarketBrowseOwnHistory(const HistoryMarketOfferList &buyOffers, const HistoryMarketOfferList &sellOffers) const {
	if (client) {
		client->sendMarketBrowseOwnHistory(buyOffers, sellOffers);
	}
}

void Player::sendMarketDetail(uint16_t itemId, uint8_t tier) const {
	if (client) {
		client->sendMarketDetail(itemId, tier);
	}
}

void Player::sendMarketAcceptOffer(const MarketOfferEx &offer) const {
	if (client) {
		client->sendMarketAcceptOffer(offer);
	}
}

void Player::sendMarketCancelOffer(const MarketOfferEx &offer) const {
	if (client) {
		client->sendMarketCancelOffer(offer);
	}
}

void Player::sendTradeItemRequest(const std::string &traderName, const std::shared_ptr<Item> &item, bool ack) const {
	if (client) {
		client->sendTradeItemRequest(traderName, item, ack);
	}
}

void Player::sendTradeClose() const {
	if (client) {
		client->sendCloseTrade();
	}
}

void Player::sendWorldLight(LightInfo lightInfo) const {
	if (client) {
		client->sendWorldLight(lightInfo);
	}
}

void Player::sendTibiaTime(int32_t time) const {
	if (client) {
		client->sendTibiaTime(time);
	}
}

void Player::sendChannelsDialog() const {
	if (client) {
		client->sendChannelsDialog();
	}
}

void Player::sendOpenPrivateChannel(const std::string &receiver) const {
	if (client) {
		client->sendOpenPrivateChannel(receiver);
	}
}

void Player::sendExperienceTracker(int64_t rawExp, int64_t finalExp) const {
	if (client) {
		client->sendExperienceTracker(rawExp, finalExp);
	}
}

void Player::sendOutfitWindow() const {
	if (client) {
		client->sendOutfitWindow();
	}
}

void Player::sendCyclopediaHouseList(const HouseMap &houses) const {
	if (client) {
		client->sendCyclopediaHouseList(houses);
	}
}
void Player::sendResourceBalance(Resource_t resourceType, uint64_t value) const {
	if (client) {
		client->sendResourceBalance(resourceType, value);
	}
}
void Player::sendHouseAuctionMessage(uint32_t houseId, HouseAuctionType type, uint8_t index, bool bidSuccess /* = false*/) const {
	if (client) {
		client->sendHouseAuctionMessage(houseId, type, index, bidSuccess);
	}
}

// Imbuements
void Player::applyScrollImbuement(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &scrollItem) {
	if (!item || !scrollItem) {
		return;
	}

	const auto freeImbuementSlot = item->getFreeImbuementSlot();
	if (freeImbuementSlot < 0) {
		return;
	}

	const Imbuement* imbuement = g_imbuements().getImbuementByScrollID(scrollItem->getID());
	if (!imbuement) {
		return;
	}

	const BaseImbuement* baseImbuement = g_imbuements().getBaseByID(imbuement->getBaseID());
	if (!baseImbuement) {
		return;
	}

	const auto &thisPlayer = getPlayer();
	if (!item->canAddImbuement(static_cast<uint8_t>(freeImbuementSlot), thisPlayer, imbuement)) {
		return;
	}

	if (g_game().internalRemoveItem(scrollItem, 1) != RETURNVALUE_NOERROR) {
		g_logger().error("[Player::applyScrollImbuement] - Failed to remove scroll item {} from player {}", scrollItem->getID(), getName());
		return;
	}

	item->setImbuement(freeImbuementSlot, imbuement->getID(), baseImbuement->duration);
	g_imbuementDecay().startImbuementDecay(item);

	if (item->getParent() == getPlayer()) {
		addItemImbuementStats(imbuement);
	}
}

void Player::createScrollImbuement(const Imbuement* imbuement) {
	if (!imbuement) {
		return;
	}

	const BaseImbuement* baseImbuement = g_imbuements().getBaseByID(imbuement->getBaseID());
	if (!baseImbuement) {
		return;
	}

	const auto &items = imbuement->getItems();
	for (auto &[itemId, amount] : items) {
		const auto playerItemAmount = getItemTypeCount(itemId) + getStashItemCount(itemId);
		if (playerItemAmount < amount) {
			sendImbuementResult("You don't have all necessary items.");
			return;
		}
	}

	auto emptyScrollsCount = getItemTypeCount(ITEM_EMPTY_IMBUEMENT_SCROLL) + getStashItemCount(ITEM_EMPTY_IMBUEMENT_SCROLL);
	if (emptyScrollsCount == 0) {
		sendImbuementResult("You don't have all necessary items.");
		return;
	}

	uint32_t price = baseImbuement->price;
	if (!g_game().removeMoney(static_self_cast<Player>(), price, 0, true)) {
		const std::string message = fmt::format("You don't have {} gold coins.", price);

		g_logger().error("[Player::onApplyImbuement] - An error occurred while player with name {} try to apply imbuement, player do not have money", this->getName());
		sendImbuementResult(message);
		return;
	}

	g_metrics().addCounter("balance_decrease", price, { { "player", getName() }, { "context", "apply_imbuement" } });

	for (const auto &[key, value] : items) {
		const uint32_t inventoryItemCount = getItemTypeCount(key);
		if (inventoryItemCount >= value) {
			if (!removeItemOfType(key, value, -1, true)) {
				g_logger().error("[Player::createScrollImbuement] - Failed to remove {}x item {} from player {}", value, key, getName());
			}
			continue;
		}

		uint32_t mathItemCount = value;
		if (inventoryItemCount > 0 && removeItemOfType(key, inventoryItemCount, -1, false)) {
			mathItemCount = mathItemCount - inventoryItemCount;
		}

		const ItemType &itemType = Item::items[key];

		const auto withdrawItemMessage = fmt::format("Using {}x {} from your stash.", mathItemCount, itemType.name);
		withdrawItem(itemType.id, mathItemCount);
		sendTextMessage(MESSAGE_STATUS, withdrawItemMessage);
	}

	if (!removeItemCountById(ITEM_EMPTY_IMBUEMENT_SCROLL, 1, true)) {
		g_logger().error("Failed to remove empty imbuement scroll from player with name {}", getName());
		return;
	}

	const auto imbuementScrollId = imbuement->getScrollItemID();
	const auto &imbuementScroll = Item::CreateItem(imbuementScrollId, 1);
	ReturnValue ret = g_game().internalAddItem(static_self_cast<Player>(), imbuementScroll, INDEX_WHEREEVER, 0);
	if (ret != RETURNVALUE_NOERROR) {
		g_logger().error("Failed to add imbuement scroll id '{}' to player with name {}", imbuementScrollId, getName());
		sendImbuementResult("Failed to add imbuement scroll. Please contact administration.");
		return;
	}

	sendImbuementResult("Congratulations! You have successfully created an imbuement scroll.", ShowMessageDialogType::ImbuementSuccess);
	openImbuementWindow(ImbuementAction::Scroll, nullptr);
}

bool Player::clearAllImbuements(const std::shared_ptr<Item> &item) {
	if (!item) {
		return false;
	}

	auto itemSlots = item->getImbuementSlot();
	if (itemSlots == 0) {
		sendTextMessage(MESSAGE_FAILURE, "Sorry, not possible.");
		return false;
	}

	std::vector<std::pair<uint8_t, ImbuementInfo>> imbuementsToRemove;

	for (uint8_t slot = 0; slot < itemSlots; slot++) {
		ImbuementInfo imbuementInfo;
		if (item->getImbuementInfo(slot, &imbuementInfo) && imbuementInfo.imbuement) {
			(void)imbuementsToRemove.emplace_back(slot, imbuementInfo);
		}
	}

	if (imbuementsToRemove.empty()) {
		sendTextMessage(MESSAGE_FAILURE, "Sorry, not possible.");
		return false;
	}

	for (const auto &[slot, imbuementInfo] : imbuementsToRemove) {
		if (item->getParent() == getPlayer()) {
			removeItemImbuementStats(imbuementInfo.imbuement);
		}
		item->clearImbuement(slot, imbuementInfo.imbuement->getID());
	}

	return true;
}

void Player::onApplyImbuement(const Imbuement* imbuement, const std::shared_ptr<Item> &item, uint8_t slot) {
	if (!imbuement || !item) {
		return;
	}

	const auto &thisPlayer = getPlayer();
	if (!item->canAddImbuement(slot, thisPlayer, imbuement)) {
		return;
	}

	ImbuementInfo imbuementInfo;
	if (item->getImbuementInfo(slot, &imbuementInfo)) {
		g_logger().error("[Player::onApplyImbuement] - An error occurred while player with name {} try to apply imbuement, item already contains imbuement", this->getName());
		sendImbuementResult("An error occurred, please reopen imbuement window.");
		return;
	}

	if (hasMatchingImbuementInOtherSlot(item, slot, imbuement)) {
		g_logger().error("[Player::onApplyImbuement] - Player {} attempted to apply the same imbuement in multiple slots", this->getName());
		sendImbuementResult("You cannot apply the same imbuement in multiple slots.");
		return;
	}

	const auto &items = imbuement->getItems();
	for (auto &[key, value] : items) {
		const ItemType &itemType = Item::items[key];
		if (getItemTypeCount(key) + this->getStashItemCount(itemType.id) < value) {
			this->sendImbuementResult("You don't have all necessary items.");
			return;
		}
	}

	const BaseImbuement* baseImbuement = g_imbuements().getBaseByID(imbuement->getBaseID());
	if (!baseImbuement) {
		return;
	}

	uint32_t price = baseImbuement->price;

	if (!g_game().removeMoney(thisPlayer, price, 0, true)) {
		const std::string message = fmt::format("You don't have {} gold coins.", price);

		g_logger().error("[Player::onApplyImbuement] - An error occurred while player with name {} try to apply imbuement, player do not have money", this->getName());
		sendImbuementResult(message);
		return;
	}

	g_metrics().addCounter("balance_decrease", price, { { "player", getName() }, { "context", "apply_imbuement" } });

	for (auto &[key, value] : items) {
		std::stringstream withdrawItemMessage;

		const uint32_t inventoryItemCount = getItemTypeCount(key);
		if (inventoryItemCount >= value) {
			if (!removeItemOfType(key, value, -1, true)) {
				g_logger().error("[Player::onApplyImbuement] - Failed to remove {}x item {} from player {}", value, key, getName());
			}
			continue;
		}

		uint32_t mathItemCount = value;
		if (inventoryItemCount > 0 && removeItemOfType(key, inventoryItemCount, -1, false)) {
			mathItemCount = mathItemCount - inventoryItemCount;
		}

		const ItemType &itemType = Item::items[key];

		withdrawItemMessage << "Using " << mathItemCount << "x " << itemType.name << " from your stash. ";
		(void)withdrawItem(itemType.id, mathItemCount);
		sendTextMessage(MESSAGE_STATUS, withdrawItemMessage.str());
	}

	// Update imbuement stats item if the item is equipped
	if (item->getParent() == thisPlayer) {
		ImbuementInfo oldImb;
		if (item->getImbuementInfo(slot, &oldImb) && oldImb.imbuement) {
			removeItemImbuementStats(oldImb.imbuement);
		}

		addItemImbuementStats(imbuement);
	}
	item->setImbuement(slot, imbuement->getID(), baseImbuement->duration);
	g_imbuementDecay().startImbuementDecay(item);

	openImbuementWindow(ImbuementAction::PickItem, item);
}

void Player::onClearImbuement(const std::shared_ptr<Item> &item, uint8_t slot) {
	if (!item) {
		return;
	}

	ImbuementInfo imbuementInfo;
	if (!item->getImbuementInfo(slot, &imbuementInfo)) {
		g_logger().error("[Player::onClearImbuement] - An error occurred while player with name {} try to apply imbuement, item not contains imbuement", this->getName());
		sendImbuementResult("An error occurred, please reopen imbuement window.", ShowMessageDialogType::ClearingError);
		return;
	}

	const BaseImbuement* baseImbuement = g_imbuements().getBaseByID(imbuementInfo.imbuement->getBaseID());
	if (!baseImbuement) {
		return;
	}

	if (!g_game().removeMoney(static_self_cast<Player>(), baseImbuement->removeCost, 0, true)) {
		const std::string message = fmt::format("You don't have {} gold coins.", baseImbuement->removeCost);

		g_logger().error("[Player::onClearImbuement] - An error occurred while player with name {} try to apply imbuement, player do not have money", this->getName());
		sendImbuementResult(message, ShowMessageDialogType::ClearingError);
		openImbuementWindow(ImbuementAction::PickItem, item);
		return;
	}
	g_metrics().addCounter("balance_decrease", baseImbuement->removeCost, { { "player", getName() }, { "context", "clear_imbuement" } });

	if (item->getParent() == getPlayer()) {
		removeItemImbuementStats(imbuementInfo.imbuement);
	}

	item->clearImbuement(slot, imbuementInfo.imbuement->getID());
	openImbuementWindow(ImbuementAction::PickItem, item);
}

void Player::openImbuementWindow(ImbuementAction action, const std::shared_ptr<Item> &item) {
	if (!client) {
		return;
	}

	updateImbuementTrackerStats();

	client->openImbuementWindow(action, item);
}

// inventory

void Player::onChangeZone(ZoneType_t zone) {
	if (zone == ZONE_PROTECTION) {
		if (getAttackedCreature() && !hasFlag(PlayerFlags_t::IgnoreProtectionZone)) {
			setAttackedCreature(nullptr);
			onAttackedCreatureDisappear(false);
		}

		if (!g_configManager().getBoolean(TOGGLE_MOUNT_IN_PZ) && !group->access && isMounted()) {
			dismount();
			g_game().internalCreatureChangeOutfit(getPlayer(), defaultOutfit);
			wasMounted = true;
		}
	} else {
		int32_t ticks = g_configManager().getNumber(STAIRHOP_DELAY);
		if (ticks > 0) {
			if (const auto &condition = Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_PACIFIED, ticks, 0)) {
				addCondition(condition);
			}
		}
		if (wasMounted) {
			toggleMount(true);
			wasMounted = false;
		}
	}

	updateImbuementTrackerStats();
	wheel().onThink(true);
	wheel().sendGiftOfLifeCooldown();
	g_game().updateCreatureWalkthrough(static_self_cast<Player>());
	sendIcons();
	g_events().eventPlayerOnChangeZone(static_self_cast<Player>(), zone);

	g_callbacks().executeCallback(EventCallback_t::playerOnChangeZone, getPlayer(), zone);
}

void Player::onAttackedCreatureChangeZone(ZoneType_t zone) {
	const auto &attackedCreature = getAttackedCreature();
	if (!attackedCreature) {
		return;
	}
	if (zone == ZONE_PROTECTION) {
		if (!hasFlag(PlayerFlags_t::IgnoreProtectionZone)) {
			setAttackedCreature(nullptr);
			onAttackedCreatureDisappear(false);
		}
	} else if (zone == ZONE_NOPVP) {
		if (attackedCreature->getPlayer()) {
			if (!hasFlag(PlayerFlags_t::IgnoreProtectionZone)) {
				setAttackedCreature(nullptr);
				onAttackedCreatureDisappear(false);
			}
		}
	} else if (zone == ZONE_NORMAL && g_game().getWorldType() == WORLD_TYPE_NO_PVP) {
		// attackedCreature can leave a pvp zone if not pzlocked
		if (attackedCreature->getPlayer()) {
			setAttackedCreature(nullptr);
			onAttackedCreatureDisappear(false);
		}
	}
}

bool Player::openShopWindow(const std::shared_ptr<Npc> &npc, const std::vector<ShopBlock> &shopItems) {
	Benchmark brenchmark;
	if (!npc) {
		g_logger().error("[Player::openShopWindow] - Npc is wrong or nullptr");
		return false;
	}

	if (npc->isShopPlayer(getGUID()) && npc->getShopItemVector(getGUID()).size() == shopItems.size()) {
		g_logger().debug("[Player::openShopWindow] - Player {} is already in shop window", getName());
		return false;
	}

	npc->addShopPlayer(getGUID(), shopItems);

	setShopOwner(npc);

	sendShop(npc);
	std::map<uint16_t, uint16_t> inventoryMap;
	sendSaleItemList(getAllSaleItemIdAndCount(inventoryMap));

	g_logger().debug("[Player::openShopWindow] - Player {} has opened shop window in {} ms", getName(), brenchmark.duration());
	return true;
}

bool Player::closeShopWindow() {
	if (!shopOwner) {
		return false;
	}

	shopOwner->removeShopPlayer(getGUID());
	setShopOwner(nullptr);

	sendCloseShop();
	return true;
}

void Player::onWalk(Direction &dir) {
	if (hasCondition(CONDITION_FEARED)) {
		const Position pos = getNextPosition(dir, getPosition());

		const auto &tile = g_game().map.getTile(pos);
		if (tile) {
			const auto &field = tile->getFieldItem();
			if (field && !field->isBlocking() && field->getDamage() != 0) {
				setNextActionTask(nullptr);
				setNextAction(OTSYS_TIME() + getStepDuration(dir));
				return;
			}
		}
	}

	Creature::onWalk(dir);
	setNextActionTask(nullptr);

	g_callbacks().executeCallback(EventCallback_t::playerOnWalk, getPlayer(), dir);
}

void Player::checkTradeState(const std::shared_ptr<Item> &item) {
	if (!tradeItem || tradeState == TRADE_TRANSFER) {
		return;
	}

	if (tradeItem == item) {
		g_game().internalCloseTrade(static_self_cast<Player>());
	} else {
		auto container = std::dynamic_pointer_cast<Container>(item->getParent());
		while (container) {
			if (container == tradeItem) {
				g_game().internalCloseTrade(static_self_cast<Player>());
				break;
			}

			container = std::dynamic_pointer_cast<Container>(container->getParent());
		}
	}
}

void Player::setNextWalkActionTask(const std::shared_ptr<Task> &task) {
	if (walkTaskEvent != 0) {
		g_dispatcher().stopEvent(walkTaskEvent);
		walkTaskEvent = 0;
	}

	if (task) {
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());
	}
	walkTask = task;
}

void Player::setNextWalkTask(const std::shared_ptr<Task> &task) {
	if (nextStepEvent != 0) {
		g_dispatcher().stopEvent(nextStepEvent);
		nextStepEvent = 0;
	}

	if (task) {
		task->setLane(DispatcherLane::PlayerWalk);
		task->setProducerToken(getID());
		nextStepEvent = g_dispatcher().scheduleEvent(task);
		if (nextStepEvent == 0) {
			sendCancelWalk();
			return;
		}
		resetIdleTime();
	}
}

void Player::setNextActionTask(const std::shared_ptr<Task> &task, bool resetIdleTime /*= true */) {
	if (actionTaskEvent != 0) {
		g_dispatcher().stopEvent(actionTaskEvent);
		actionTaskEvent = 0;
	}

	if (!inEventMovePush && !g_configManager().getBoolean(PUSH_WHEN_ATTACKING)) {
		cancelPush();
	}

	if (task) {
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());
		actionTaskEvent = g_dispatcher().scheduleEvent(task);
		if (actionTaskEvent == 0) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
			return;
		}
		if (resetIdleTime) {
			this->resetIdleTime();
		}
	}
}

void Player::setNextActionPushTask(const std::shared_ptr<Task> &task) {
	if (actionTaskEventPush != 0) {
		g_dispatcher().stopEvent(actionTaskEventPush);
		actionTaskEventPush = 0;
	}

	if (task) {
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());
		actionTaskEventPush = g_dispatcher().scheduleEvent(task);
		if (actionTaskEventPush == 0) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		}
	}
}

void Player::setNextPotionActionTask(const std::shared_ptr<Task> &task) {
	if (actionPotionTaskEvent != 0) {
		g_dispatcher().stopEvent(actionPotionTaskEvent);
		actionPotionTaskEvent = 0;
	}

	cancelPush();

	if (task) {
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());
		actionPotionTaskEvent = g_dispatcher().scheduleEvent(task);
		if (actionPotionTaskEvent == 0) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		}
		// resetIdleTime();
	}
}

void Player::setModuleDelay(uint8_t byteortype, int16_t delay) {
	moduleDelayMap[byteortype] = OTSYS_TIME() + delay;
}

bool Player::canRunModule(uint8_t byteortype) {
	if (!moduleDelayMap[byteortype]) {
		return true;
	}
	return moduleDelayMap[byteortype] <= OTSYS_TIME();
}

uint32_t Player::getNextActionTime() const {
	return std::max<int64_t>(SCHEDULER_MINTICKS, nextAction - OTSYS_TIME());
}

uint32_t Player::getNextPotionActionTime() const {
	return std::max<int64_t>(SCHEDULER_MINTICKS, nextPotionAction - OTSYS_TIME());
}

std::shared_ptr<Item> Player::getWriteItem(uint32_t &retWindowTextId, uint16_t &retMaxWriteLen) {
	retWindowTextId = this->windowTextId;
	retMaxWriteLen = this->maxWriteLen;
	return writeItem;
}

void Player::setWriteItem(const std::shared_ptr<Item> &item, uint16_t maxWriteLength) {
	windowTextId++;

	if (item) {
		writeItem = item;
		this->maxWriteLen = maxWriteLength;
	} else {
		writeItem = nullptr;
		this->maxWriteLen = 0;
	}
}

std::shared_ptr<House> Player::getEditHouse(uint32_t &retWindowTextId, uint32_t &retListId) {
	retWindowTextId = this->windowTextId;
	retListId = this->editListId;
	return editHouse;
}

void Player::setEditHouse(const std::shared_ptr<House> &house, uint32_t listId) {
	windowTextId++;
	editHouse = house;
	editListId = listId;
}

void Player::learnInstantSpell(const std::string &spellName) {
	if (!hasLearnedInstantSpell(spellName)) {
		learnedInstantSpellList.emplace_back(spellName);
	}
}

void Player::forgetInstantSpell(const std::string &spellName) {
	std::erase(learnedInstantSpellList, spellName);
}

bool Player::hasLearnedInstantSpell(const std::string &spellName) const {
	if (hasFlag(PlayerFlags_t::CannotUseSpells)) {
		return false;
	}

	if (hasFlag(PlayerFlags_t::IgnoreSpellCheck)) {
		return true;
	}

	return std::ranges::any_of(learnedInstantSpellList, [&](const auto &learnedSpellName) {
		return strcasecmp(learnedSpellName.c_str(), spellName.c_str()) == 0;
	});
}

void Player::updateRegeneration() const {
	if (!vocation) {
		return;
	}

	const auto &condition = getCondition(CONDITION_REGENERATION, CONDITIONID_DEFAULT);
	if (condition) {
		condition->setParam(CONDITION_PARAM_HEALTHGAIN, vocation->getHealthGainAmount());
		condition->setParam(CONDITION_PARAM_HEALTHTICKS, vocation->getHealthGainTicks());
		condition->setParam(CONDITION_PARAM_MANAGAIN, vocation->getManaGainAmount());
		condition->setParam(CONDITION_PARAM_MANATICKS, vocation->getManaGainTicks());
	}
}

void Player::setScheduledSaleUpdate(bool scheduled) {
	scheduledSaleUpdate = scheduled;
}

bool Player::getScheduledSaleUpdate() const {
	return scheduledSaleUpdate;
}

bool Player::inPushEvent() const {
	return inEventMovePush;
}

void Player::pushEvent(bool b) {
	inEventMovePush = b;
}

bool Player::walkExhausted() const {
	if (hasCondition(CONDITION_PARALYZE)) {
		return lastWalking > OTSYS_TIME();
	}

	return false;
}

void Player::setWalkExhaust(int64_t value) {
	lastWalking = OTSYS_TIME() + value;
}

void Player::updateParalyzeWalkExhaust() {
	if (!hasCondition(CONDITION_PARALYZE)) {
		return;
	}

	const int32_t walkDelay = getWalkDelay();
	if (walkDelay > 0) {
		setWalkExhaust(walkDelay);
	}
}

const std::map<uint8_t, OpenContainer> &Player::getOpenContainers() const {
	return openContainers;
}

uint16_t Player::getBaseXpGain() const {
	return baseXpGain;
}

void Player::setBaseXpGain(uint16_t value) {
	baseXpGain = std::min<uint16_t>(std::numeric_limits<uint16_t>::max(), value);
}

uint16_t Player::getVoucherXpBoost() const {
	return voucherXpBoost;
}

void Player::setVoucherXpBoost(uint16_t value) {
	voucherXpBoost = std::min<uint16_t>(std::numeric_limits<uint16_t>::max(), value);
}

uint16_t Player::getGrindingXpBoost() const {
	return grindingXpBoost;
}

uint16_t Player::getDisplayGrindingXpBoost() const {
	return std::clamp<uint16_t>(grindingXpBoost * (baseXpGain / 100), 0, std::numeric_limits<uint16_t>::max());
}

void Player::setGrindingXpBoost(uint16_t value) {
	grindingXpBoost = std::min<uint16_t>(std::numeric_limits<uint16_t>::max(), value);
}

uint16_t Player::getXpBoostPercent() const {
	return xpBoostPercent;
}

uint16_t Player::getDisplayXpBoostPercent() const {
	if (xpBoostTime == 0) {
		return 0;
	}

	return std::clamp<uint16_t>(xpBoostPercent * (baseXpGain / 100), 0, std::numeric_limits<uint16_t>::max());
}

void Player::setXpBoostPercent(uint16_t percent) {
	xpBoostPercent = percent;
	sendStats();
}

uint16_t Player::getStaminaXpBoost() const {
	return staminaXpBoost;
}

void Player::setStaminaXpBoost(uint16_t value) {
	staminaXpBoost = std::min<uint16_t>(std::numeric_limits<uint16_t>::max(), value);
}

void Player::setXpBoostTime(uint16_t timeLeft) {
	const bool hadXpBoost = xpBoostTime > 0;

	// only allow time boosts of 12 hours or less
	if (timeLeft > 12 * 3600) {
		xpBoostTime = 12 * 3600;
	} else {
		xpBoostTime = timeLeft;
	}

	if (hadXpBoost != (xpBoostTime > 0)) {
		sendStats();
	}
}

uint16_t Player::getXpBoostTime() const {
	return xpBoostTime;
}

int32_t Player::getIdleTime() const {
	return idleTime;
}

void Player::setTraining(bool value) {
	for (const auto &[key, player] : g_game().getPlayers()) {
		if (!this->isInGhostMode() || player->isAccessPlayer()) {
			player->vip().notifyStatusChange(static_self_cast<Player>(), value ? VipStatus_t::Training : VipStatus_t::Online, false);
		}
	}
	vip().setStatus(VipStatus_t::Training);
	setExerciseTraining(value);
}

void Player::addItemImbuementStats(const Imbuement* imbuement) {
	if (!imbuement) {
		return;
	}

	bool requestUpdate = false;
	// Check imbuement skills
	for (int32_t skill = SKILL_FIRST; skill <= SKILL_LAST; ++skill) {
		if (imbuement->skills[skill]) {
			requestUpdate = true;
			setVarSkill(static_cast<skills_t>(skill), imbuement->skills[skill]);
		}
	}

	// Check imbuement magic level
	for (int32_t stat = STAT_FIRST; stat <= STAT_LAST; ++stat) {
		if (imbuement->stats[stat]) {
			requestUpdate = true;
			setVarStats(static_cast<stats_t>(stat), imbuement->stats[stat]);
		}
	}

	// Add imbuement speed
	if (imbuement->speed != 0) {
		g_game().changeSpeed(static_self_cast<Player>(), imbuement->speed);
	}

	// Add imbuement capacity
	if (imbuement->capacity != 0) {
		requestUpdate = true;
		bonusCapacity = (capacity * imbuement->capacity) / 100;
	}

	if (requestUpdate) {
		sendStats();
		sendSkills();
	}
}

void Player::removeItemImbuementStats(const Imbuement* imbuement) {
	if (!imbuement) {
		return;
	}

	bool requestUpdate = false;

	for (int32_t skill = SKILL_FIRST; skill <= SKILL_LAST; ++skill) {
		if (imbuement->skills[skill]) {
			requestUpdate = true;
			setVarSkill(static_cast<skills_t>(skill), -imbuement->skills[skill]);
		}
	}

	// Check imbuement magic level
	for (int32_t stat = STAT_FIRST; stat <= STAT_LAST; ++stat) {
		if (imbuement->stats[stat]) {
			requestUpdate = true;
			setVarStats(static_cast<stats_t>(stat), -imbuement->stats[stat]);
		}
	}

	// Remove imbuement speed
	if (imbuement->speed != 0) {
		g_game().changeSpeed(static_self_cast<Player>(), -imbuement->speed);
	}

	// Remove imbuement capacity
	if (imbuement->capacity != 0) {
		requestUpdate = true;
		bonusCapacity = 0;
	}

	if (requestUpdate) {
		sendStats();
		sendSkills();
	}
}

void Player::updateImbuementTrackerStats() const {
	if (!imbuementTrackerWindowOpen) {
		if (m_pendingImbuementTrackerEventId != 0) {
			g_dispatcher().stopEvent(m_pendingImbuementTrackerEventId);
			m_pendingImbuementTrackerEventId = 0;
		}
		m_hasPendingImbuementTrackerUpdate = false;
		return;
	}

	const int64_t currentTime = OTSYS_TIME();
	const int64_t elapsed = currentTime - m_lastImbuementTrackerUpdate;
	if (elapsed < 1000) {
		if (!m_hasPendingImbuementTrackerUpdate) {
			m_hasPendingImbuementTrackerUpdate = true;
			const uint32_t delay = std::max<uint32_t>(static_cast<uint32_t>(1000 - elapsed), SCHEDULER_MINTICKS);
			m_pendingImbuementTrackerEventId = g_dispatcher().scheduleEvent(
				delay,
				[playerId = getID()] {
					const auto &player = g_game().getPlayerByID(playerId);
					if (!player || player->isRemoved()) {
						return;
					}

					player->m_hasPendingImbuementTrackerUpdate = false;
					player->m_pendingImbuementTrackerEventId = 0;
					player->updateImbuementTrackerStats();
				},
				__FUNCTION__,
				DispatcherLane::PlayerAction,
				getID()
			);
			if (m_pendingImbuementTrackerEventId == 0) {
				m_hasPendingImbuementTrackerUpdate = false;
			}
		}
		return;
	}

	m_lastImbuementTrackerUpdate = currentTime;
	g_game().playerRequestInventoryImbuements(getID(), true);
}

// User Interface action exhaustion

bool Player::isUIExhausted(uint32_t exhaustionTime) const {
	return (OTSYS_TIME() - lastUIInteraction < exhaustionTime);
}

void Player::updateUIExhausted() {
	lastUIInteraction = OTSYS_TIME();
}

bool Player::isQuickLootListedItem(const std::shared_ptr<Item> &item) const {
	if (!item) {
		return false;
	}

	auto it = std::ranges::find(quickLootListItemIds, item->getID());
	return it != quickLootListItemIds.end();
}

void Player::setNextAction(int64_t time) {
	if (time > nextAction) {
		nextAction = time;
	}
}

bool Player::canDoAction() const {
	return nextAction <= OTSYS_TIME();
}

void Player::setNextNecklaceAction(int64_t time) {
	if (time > nextNecklaceAction) {
		nextNecklaceAction = time;
	}
}

void Player::setNextRingAction(int64_t time) {
	if (time > nextRingAction) {
		nextRingAction = time;
	}
}

bool Player::canEquipNecklace() const {
	return OTSYS_TIME() >= nextNecklaceAction;
}

bool Player::canEquipRing() const {
	return OTSYS_TIME() >= nextRingAction;
}

void Player::setNextPotionAction(int64_t time) {
	if (time > nextPotionAction) {
		nextPotionAction = time;
	}
}

bool Player::canDoPotionAction() const {
	return nextPotionAction <= OTSYS_TIME();
}

void Player::setLoginProtection(int64_t time) {
	loginProtectionTime = OTSYS_TIME() + time;
}
bool Player::isLoginProtected() const {
	return loginProtectionTime > OTSYS_TIME();
}
void Player::resetLoginProtection() {
	loginProtectionTime = 0;
}

void Player::setProtection(bool status) {
	connProtected = status;
}
bool Player::isProtected() {
	return connProtected;
}

void Player::cancelPush() {
	if (actionTaskEventPush != 0) {
		g_dispatcher().stopEvent(actionTaskEventPush);
		actionTaskEventPush = 0;
		inEventMovePush = false;
	}
}

uint32_t Player::isMuted() const {
	if (hasFlag(PlayerFlags_t::CannotBeMuted)) {
		return 0;
	}

	int32_t muteTicks = 0;
	for (const auto &condition : conditions) {
		if (condition->getType() == CONDITION_MUTED && condition->getTicks() > muteTicks) {
			muteTicks = condition->getTicks();
		}
	}
	return static_cast<uint32_t>(muteTicks) / 1000;
}

void Player::addMessageBuffer() {
	if (MessageBufferCount > 0 && g_configManager().getNumber(MAX_MESSAGEBUFFER) != 0 && !hasFlag(PlayerFlags_t::CannotBeMuted)) {
		--MessageBufferCount;
	}
}

void Player::removeMessageBuffer() {
	if (hasFlag(PlayerFlags_t::CannotBeMuted)) {
		return;
	}

	const int32_t maxMessageBuffer = g_configManager().getNumber(MAX_MESSAGEBUFFER);
	if (maxMessageBuffer != 0 && MessageBufferCount <= maxMessageBuffer + 1) {
		if (++MessageBufferCount > maxMessageBuffer) {
			uint32_t muteCount = 1;
			const auto it = muteCountMap.find(guid);
			if (it != muteCountMap.end()) {
				muteCount = it->second;
			}

			const uint32_t muteTime = 5 * muteCount * muteCount;
			muteCountMap[guid] = muteCount + 1;
			const auto &condition = Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_MUTED, muteTime * 1000, 0);
			addCondition(condition);

			std::ostringstream ss;
			ss << "You are muted for " << muteTime << " seconds.";
			sendTextMessage(MESSAGE_FAILURE, ss.str());
		}
	}
}

void Player::drainHealth(const std::shared_ptr<Creature> &attacker, int32_t damage) {
	if (PLAYER_SOUND_HEALTH_CHANGE >= static_cast<uint32_t>(uniform_random(1, 100))) {
		g_game().sendSingleSoundEffect(static_self_cast<Player>()->getPosition(), sex == PLAYERSEX_FEMALE ? SoundEffect_t::HUMAN_FEMALE_BARK : SoundEffect_t::HUMAN_MALE_BARK, getPlayer());
	}

	Creature::drainHealth(attacker, damage);
	sendStats();
}

void Player::drainMana(const std::shared_ptr<Creature> &attacker, int32_t manaLoss, int32_t creditedDamage) {
	Creature::drainMana(attacker, manaLoss, creditedDamage);
	sendStats();
}

/**
 * @brief Apply mana spent to magic level progression and notify each level gained.
 */
void Player::addManaSpent(uint64_t amount) {
	if (hasFlag(PlayerFlags_t::NotGainMana)) {
		return;
	}

	uint64_t currReqMana = vocation->getReqMana(magLevel);
	uint64_t nextReqMana = vocation->getReqMana(magLevel + 1);
	if (currReqMana >= nextReqMana) {
		// player has reached max magic level
		return;
	}

	g_events().eventPlayerOnGainSkillTries(static_self_cast<Player>(), SKILL_MAGLEVEL, amount);
	g_callbacks().executeCallback(EventCallback_t::playerOnGainSkillTries, getPlayer(), SKILL_MAGLEVEL, amount);
	if (amount == 0) {
		return;
	}

	bool sendUpdateStats = false;
	while ((manaSpent + amount) >= nextReqMana) {
		amount -= nextReqMana - manaSpent;

		magLevel++;
		manaSpent = 0;

		std::ostringstream ss;
		ss << "You advanced to magic level " << magLevel << '.';
		sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
		sendSkillAdvance(SKILL_MAGLEVEL, magLevel);

		g_creatureEvents().playerAdvance(static_self_cast<Player>(), SKILL_MAGLEVEL, magLevel - 1, magLevel);

		sendUpdateStats = true;
		currReqMana = nextReqMana;
		nextReqMana = vocation->getReqMana(magLevel + 1);
		if (currReqMana >= nextReqMana) {
			return;
		}
	}

	manaSpent += amount;

	const uint8_t oldPercent = magLevelPercent;
	if (nextReqMana > currReqMana) {
		magLevelPercent = Player::getPercentLevel(manaSpent, nextReqMana);
	} else {
		magLevelPercent = 0;
	}

	if (oldPercent != magLevelPercent) {
		sendUpdateStats = true;
	}

	if (sendUpdateStats) {
		sendStats();
		sendSkills();
	}
}

void Player::addExperience(const std::shared_ptr<Creature> &target, uint64_t exp, bool sendText /* = false*/) {
	uint64_t currLevelExp = getExpForLevel(level);
	uint64_t nextLevelExp = getExpForLevel(level + 1);
	uint64_t rawExp = exp;
	if (currLevelExp >= nextLevelExp) {
		// player has reached max level
		levelPercent = 0;
		sendStats();
		return;
	}

	g_callbacks().executeCallback<EventCallback_t::playerOnGainExperience>(getPlayer(), target, std::ref(exp), std::ref(rawExp));

	g_events().eventPlayerOnGainExperience(static_self_cast<Player>(), target, exp, rawExp);
	if (exp == 0) {
		return;
	}

	const auto rate = exp / rawExp;
	const std::map<std::string, std::string> attrs({ { "player", getName() }, { "level", std::to_string(getLevel()) }, { "rate", std::to_string(rate) } });
	if (sendText) {
		g_metrics().addCounter("player_experience_raw", rawExp, attrs);
		g_metrics().addCounter("player_experience_actual", exp, attrs);
	} else {
		g_metrics().addCounter("player_experience_bonus_raw", rawExp, attrs);
		g_metrics().addCounter("player_experience_bonus_actual", exp, attrs);
	}

	// Hazard system experience
	const auto &monster = target && target->getMonster() ? target->getMonster() : nullptr;
	const bool handleHazardExperience = monster && monster->getHazard() && getHazardSystemPoints() > 0;
	if (handleHazardExperience) {
		exp += (exp * (1.75 * getHazardSystemPoints() * g_configManager().getFloat(HAZARD_EXP_BONUS_MULTIPLIER))) / 100.;
	}

	const bool handleAnimusMastery = monster && animusMastery().has(monster->getMonsterType()->name);
	float animusMasteryMultiplier = 0;

	if (handleAnimusMastery) {
		animusMasteryMultiplier = animusMastery().getExperienceMultiplier();
		exp *= animusMasteryMultiplier;
	}

	experience += exp;

	if (sendText) {
		std::string expString = fmt::format("{} experience point{}.", exp, (exp != 1 ? "s" : ""));
		if (isVip()) {
			uint8_t expPercent = g_configManager().getNumber(VIP_BONUS_EXP);
			if (expPercent > 0) {
				expString = expString + fmt::format(" (VIP bonus {}%)", expPercent > 100 ? 100 : expPercent);
			}
		}

		if (handleAnimusMastery) {
			expString = fmt::format("{} (animus mastery bonus {:.1f}%)", expString, (animusMasteryMultiplier - 1) * 100);
		}

		TextMessage message(MESSAGE_EXPERIENCE, "You gained " + expString + (handleHazardExperience ? " (Hazard)" : ""));
		message.position = position;
		message.primary.value = exp;
		message.primary.color = TEXTCOLOR_WHITE_EXP;
		sendTextMessage(message);

		auto spectators = Spectators().find<Player>(position);
		spectators.erase(static_self_cast<Player>());
		if (!spectators.empty()) {
			message.type = MESSAGE_EXPERIENCE_OTHERS;
			message.text = getName() + " gained " + expString;
			for (const auto &spectator : spectators) {
				spectator->getPlayer()->sendTextMessage(message);
			}
		}
	}

	const uint32_t prevLevel = level;
	while (experience >= nextLevelExp) {
		++level;
		// Player stats gain for vocations level <= 8
		if (vocation->getId() != VOCATION_NONE && level <= 8) {
			const auto &noneVocation = g_vocations().getVocation(VOCATION_NONE);
			healthMax += noneVocation->getHPGain();
			health += noneVocation->getHPGain();
			manaMax += noneVocation->getManaGain();
			mana += noneVocation->getManaGain();
			capacity += noneVocation->getCapGain();
		} else {
			healthMax += vocation->getHPGain();
			health += vocation->getHPGain();
			manaMax += vocation->getManaGain();
			mana += vocation->getManaGain();
			capacity += vocation->getCapGain();
		}

		currLevelExp = nextLevelExp;
		nextLevelExp = getExpForLevel(level + 1);
		if (currLevelExp >= nextLevelExp) {
			// player has reached max level
			break;
		}
	}

	if (prevLevel != level) {
		health = healthMax;
		mana = manaMax;

		updateBaseSpeed();
		setBaseSpeed(getBaseSpeed());
		g_game().changeSpeed(static_self_cast<Player>(), 0);
		g_game().addCreatureHealth(static_self_cast<Player>());
		g_game().addPlayerMana(static_self_cast<Player>());

		if (m_party) {
			m_party->updateSharedExperience();
		}

		g_creatureEvents().playerAdvance(static_self_cast<Player>(), SKILL_LEVEL, prevLevel, level);

		std::ostringstream ss;
		ss << "You advanced from Level " << prevLevel << " to Level " << level << '.';
		sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
		sendTakeScreenshot(SCREENSHOT_TYPE_LEVELUP);
	}

	if (nextLevelExp > currLevelExp) {
		levelPercent = Player::getPercentLevel(experience - currLevelExp, nextLevelExp - currLevelExp);
	} else {
		levelPercent = 0;
	}
	sendStats();
	sendExperienceTracker(rawExp, exp);
}

void Player::removeExperience(uint64_t exp, bool sendText /* = false*/) {
	if (experience == 0 || exp == 0) {
		return;
	}

	g_events().eventPlayerOnLoseExperience(static_self_cast<Player>(), exp);
	g_callbacks().executeCallback(EventCallback_t::playerOnLoseExperience, getPlayer(), std::ref(exp));
	if (exp == 0) {
		return;
	}

	uint64_t lostExp = experience;
	experience = std::max<int64_t>(0, experience - exp);

	if (sendText) {
		lostExp -= experience;

		const std::string expString = fmt::format("You lost {} experience point{}.", lostExp, (lostExp != 1 ? "s" : ""));

		TextMessage message(MESSAGE_EXPERIENCE, expString);
		message.position = position;
		message.primary.value = lostExp;
		message.primary.color = TEXTCOLOR_RED;
		sendTextMessage(message);

		auto spectators = Spectators().find<Player>(position);
		spectators.erase(static_self_cast<Player>());
		if (!spectators.empty()) {
			message.type = MESSAGE_EXPERIENCE_OTHERS;
			message.text = getName() + " lost " + expString;
			for (const auto &spectator : spectators) {
				spectator->getPlayer()->sendTextMessage(message);
			}
		}
	}

	const uint32_t oldLevel = level;
	uint64_t currLevelExp = Player::getExpForLevel(level);

	while (level > 1 && experience < currLevelExp) {
		--level;
		// Player stats loss for vocations level <= 8
		if (vocation->getId() != VOCATION_NONE && level <= 8) {
			const auto &noneVocation = g_vocations().getVocation(VOCATION_NONE);
			healthMax = std::max<int32_t>(0, healthMax - noneVocation->getHPGain());
			manaMax = std::max<int32_t>(0, manaMax - noneVocation->getManaGain());
			capacity = std::max<int32_t>(0, capacity - noneVocation->getCapGain());
		} else {
			healthMax = std::max<int32_t>(0, healthMax - vocation->getHPGain());
			manaMax = std::max<int32_t>(0, manaMax - vocation->getManaGain());
			capacity = std::max<int32_t>(0, capacity - vocation->getCapGain());
		}
		currLevelExp = Player::getExpForLevel(level);
	}

	if (oldLevel != level) {
		health = healthMax;
		mana = manaMax;

		updateBaseSpeed();
		setBaseSpeed(getBaseSpeed());

		g_game().changeSpeed(static_self_cast<Player>(), 0);
		g_game().addCreatureHealth(static_self_cast<Player>());
		g_game().addPlayerMana(static_self_cast<Player>());

		if (m_party) {
			m_party->updateSharedExperience();
		}

		std::ostringstream ss;
		ss << "You were downgraded from Level " << oldLevel << " to Level " << level << '.';
		sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
	}

	const uint64_t nextLevelExp = Player::getExpForLevel(level + 1);
	if (nextLevelExp > currLevelExp) {
		levelPercent = Player::getPercentLevel(experience - currLevelExp, nextLevelExp - currLevelExp);
	} else {
		levelPercent = 0;
	}
	sendStats();
	sendExperienceTracker(0, -static_cast<int64_t>(exp));
}

double_t Player::getPercentLevel(uint64_t count, uint64_t nextLevelCount) {
	if (nextLevelCount == 0) {
		return 0;
	}

	const double_t result = round(((count * 100.) / nextLevelCount) * 100.) / 100.;
	if (result > 100) {
		return 0;
	}
	return result;
}

void Player::onBlockHit() {
	if (shieldBlockCount > 0) {
		--shieldBlockCount;

		if (hasShield()) {
			addSkillAdvance(SKILL_SHIELD, 1);
		}
	}
}

void Player::onTakeDamage(const std::shared_ptr<Creature> &attacker, int32_t damage) {
	// nothing here yet
}

void Player::onAttackedCreatureBlockHit(const BlockType_t &blockType) {
	lastAttackBlockType = blockType;

	switch (blockType) {
		case BLOCK_NONE: {
			addAttackSkillPoint = true;
			bloodHitCount = 30;
			shieldBlockCount = 30;
			break;
		}

		case BLOCK_DEFENSE:
		case BLOCK_ARMOR: {
			// need to draw blood every 30 hits
			if (bloodHitCount > 0) {
				addAttackSkillPoint = true;
				--bloodHitCount;
			} else {
				addAttackSkillPoint = false;
			}
			break;
		}

		default: {
			addAttackSkillPoint = false;
			break;
		}
	}
}

bool Player::hasShield() const {
	const auto &itemLeft = inventory[CONST_SLOT_LEFT];
	if (itemLeft && itemLeft->getWeaponType() == WEAPON_SHIELD) {
		return true;
	}

	const auto &itemRight = inventory[CONST_SLOT_RIGHT];
	if (itemRight && itemRight->getWeaponType() == WEAPON_SHIELD) {
		return true;
	}
	return false;
}

bool Player::isPzLocked() const {
	return pzLocked;
}

BlockType_t Player::blockHit(const std::shared_ptr<Creature> &attacker, const CombatType_t &combatType, int32_t &damage, bool checkDefense, bool checkArmor, bool field, bool applyElementalPierce) {
	BlockType_t blockType = Creature::blockHit(attacker, combatType, damage, checkDefense, checkArmor, field, applyElementalPierce);
	if (attacker) {
		sendCreatureSquare(attacker, SQ_COLOR_BLACK);
	}

	if (blockType != BLOCK_NONE) {
		return blockType;
	}

	if (damage > 0) {
		for (int32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_LAST; ++slot) {
			if (!isItemAbilityEnabled(static_cast<Slots_t>(slot))) {
				continue;
			}

			const auto &item = inventory[slot];
			if (!item) {
				continue;
			}

			for (uint8_t slotid = 0; slotid < item->getImbuementSlot(); slotid++) {
				ImbuementInfo imbuementInfo;
				if (!item->getImbuementInfo(slotid, &imbuementInfo)) {
					continue;
				}

				const int16_t &imbuementAbsorbPercent = imbuementInfo.imbuement->absorbPercent[combatTypeToIndex(combatType)];

				if (imbuementAbsorbPercent != 0) {
					damage -= std::ceil(damage * (imbuementAbsorbPercent / 100.));
				}
			}

			// Absorb Percent
			const ItemType &it = Item::items[item->getID()];
			if (it.abilities) {
				int totalAbsorbPercent = 0;
				const int16_t &absorbPercent = it.abilities->absorbPercent[combatTypeToIndex(combatType)];
				if (absorbPercent != 0) {
					totalAbsorbPercent += absorbPercent;
				}

				if (field) {
					const int16_t &fieldAbsorbPercent = it.abilities->fieldAbsorbPercent[combatTypeToIndex(combatType)];
					if (fieldAbsorbPercent != 0) {
						totalAbsorbPercent += fieldAbsorbPercent;
					}
				}

				if (totalAbsorbPercent != 0) {
					damage -= std::round(damage * (totalAbsorbPercent / 100.0));

					const auto charges = item->getAttribute<uint16_t>(ItemAttribute_t::CHARGES);
					if (charges != 0) {
						g_game().transformItem(item, item->getID(), charges - 1);
					}
				}
			}
		}

		// Wheel of destiny - apply resistance
		wheel().adjustDamageBasedOnResistanceAndSkill(damage, combatType);

		if (damage <= 0) {
			damage = 0;
			blockType = BLOCK_ARMOR;
		}
	}

	return blockType;
}

void Player::doAttacking(uint32_t interval) {
	if (lastAttack == 0) {
		lastAttack = OTSYS_TIME() - getAttackSpeed() - 1;
	}

	if (hasCondition(CONDITION_PACIFIED)) {
		return;
	}

	const auto &attackedCreature = getAttackedCreature();
	if (!attackedCreature) {
		return;
	}

	if ((OTSYS_TIME() - lastAttack) >= getAttackSpeed()) {
		bool result = false;

		const auto &tool = getWeapon();
		const auto &weapon = g_weapons().getWeapon(tool);
		uint32_t delay = getAttackSpeed();
		bool classicSpeed = g_configManager().getBoolean(CLASSIC_ATTACK_SPEED);

		if (weapon) {
			if (!weapon->interruptSwing()) {
				result = weapon->useWeapon(static_self_cast<Player>(), tool, attackedCreature);
			} else if (!classicSpeed && !canDoAction()) {
				delay = getNextActionTime();
			} else {
				result = weapon->useWeapon(static_self_cast<Player>(), tool, attackedCreature);
			}
		} else if (hasWeaponDistanceEquipped()) {
			return;
		} else {
			result = Weapon::useFist(static_self_cast<Player>(), attackedCreature);
		}

		const auto &task = createPlayerTask(
			std::max<uint32_t>(SCHEDULER_MINTICKS, delay), [self = std::weak_ptr<Creature>(getCreature())] {
				if (const auto &creature = self.lock()) {
					creature->checkCreatureAttack(true);
				} }, __FUNCTION__
		);
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());

		if (!classicSpeed) {
			setNextActionTask(task, false);
		} else {
			g_dispatcher().scheduleEvent(task);
		}

		if (result) {
			updateLastAggressiveAction();
			updateLastAttack();
		}
	}
}

void Player::death(const std::shared_ptr<Creature> &lastHitCreature) {
	if (!g_configManager().getBoolean(TOGGLE_MOUNT_IN_PZ) && isMounted()) {
		dismount();
		g_game().internalCreatureChangeOutfit(getPlayer(), defaultOutfit);
	}

	loginPosition = town->getTemplePosition();

	g_game().sendSingleSoundEffect(static_self_cast<Player>()->getPosition(), sex == PLAYERSEX_FEMALE ? SoundEffect_t::HUMAN_FEMALE_DEATH : SoundEffect_t::HUMAN_MALE_DEATH, getPlayer());
	if (skillLoss) {
		int playerDmg = 0;
		int othersDmg = 0;
		uint32_t sumLevels = 0;
		uint32_t inFightTicks = 5 * 60 * 1000;
		for (const auto &[creatureId, damageInfo] : damageMap) {
			const auto &[total, ticks] = damageInfo;
			if ((OTSYS_TIME() - ticks) <= inFightTicks) {
				const auto &damageDealer = g_game().getPlayerByID(creatureId);
				if (damageDealer) {
					playerDmg += total;
					sumLevels += damageDealer->getLevel();
				} else {
					othersDmg += total;
				}
			}
		}

		bool pvpDeath = false;
		if (playerDmg > 0 || othersDmg > 0) {
			pvpDeath = (Player::lastHitIsPlayer(lastHitCreature) || playerDmg / (playerDmg + static_cast<double>(othersDmg)) >= 0.05);
		}

		uint8_t unfairFightReduction = 100;
		if (pvpDeath && sumLevels > level) {
			double reduce = level / static_cast<double>(sumLevels);
			unfairFightReduction = std::max<uint8_t>(20, std::floor((reduce * 100) + 0.5));
		}

		// Magic level loss
		uint64_t sumMana = 0;
		uint64_t lostMana = 0;

		// Sum up all the mana
		for (uint32_t i = 1; i <= magLevel; ++i) {
			sumMana += vocation->getReqMana(i);
		}

		sumMana += manaSpent;

		double deathLossPercent = getLostPercent() * (unfairFightReduction / 100.);

		// Charm bless bestiary
		const auto charmBless = charmsArray[CHARM_BLESS];
		const auto charmBlessRaceId = charmBless.raceId;
		const auto &charm = g_iobestiary().getBestiaryCharm(CHARM_BLESS);
		if (charm && lastHitCreature && lastHitCreature->getMonster() && charmBlessRaceId != 0) {
			const auto &mType = g_monsters().getMonsterType(lastHitCreature->getName());
			if (mType && mType->info.raceid == charmBlessRaceId) {
				const auto percentReduction = charm->chance[charmBless.tier] / 100;
				deathLossPercent -= deathLossPercent * percentReduction;
			}
		}

		lostMana = static_cast<uint64_t>(sumMana * deathLossPercent);

		while (lostMana > manaSpent && magLevel > 0) {
			lostMana -= manaSpent;
			manaSpent = vocation->getReqMana(magLevel);
			magLevel--;
		}

		manaSpent -= lostMana;

		uint64_t nextReqMana = vocation->getReqMana(magLevel + 1);
		if (nextReqMana > vocation->getReqMana(magLevel)) {
			magLevelPercent = Player::getPercentLevel(manaSpent, nextReqMana);
		} else {
			magLevelPercent = 0;
		}

		// Level loss
		auto expLoss = static_cast<uint64_t>(std::ceil(experience * deathLossPercent));
		g_logger().debug("[{}] - experience lost {}", __FUNCTION__, expLoss);

		g_events().eventPlayerOnLoseExperience(static_self_cast<Player>(), expLoss);
		g_callbacks().executeCallback(EventCallback_t::playerOnLoseExperience, getPlayer(), expLoss);

		sendTextMessage(MESSAGE_EVENT_ADVANCE, "You are dead.");
		std::ostringstream lostExp;
		lostExp << "You lost " << expLoss << " experience.";

		// Skill loss
		for (uint8_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) { // For each skill
			uint64_t sumSkillTries = 0;
			for (uint16_t c = 11; c <= skills[i].level; ++c) { // Sum up all required tries for all skill levels
				sumSkillTries += vocation->getReqSkillTries(i, c);
			}

			sumSkillTries += skills[i].tries;

			auto lostSkillTries = static_cast<uint32_t>(sumSkillTries * deathLossPercent);
			while (lostSkillTries > skills[i].tries) {
				lostSkillTries -= skills[i].tries;

				if (skills[i].level <= 10) {
					skills[i].level = 10;
					skills[i].tries = 0;
					lostSkillTries = 0;
					break;
				}

				skills[i].tries = vocation->getReqSkillTries(i, skills[i].level);
				skills[i].level--;
			}

			skills[i].tries = std::max<int32_t>(0, skills[i].tries - lostSkillTries);
			skills[i].percent = Player::getPercentLevel(skills[i].tries, vocation->getReqSkillTries(i, skills[i].level));
		}

		sendTextMessage(MESSAGE_EVENT_ADVANCE, lostExp.str());

		if (expLoss != 0) {
			uint32_t oldLevel = level;

			if (vocation->getId() == VOCATION_NONE || level > 7) {
				experience -= expLoss;
			}

			while (level > 1 && experience < Player::getExpForLevel(level)) {
				--level;
				healthMax = std::max<int32_t>(0, healthMax - vocation->getHPGain());
				manaMax = std::max<int32_t>(0, manaMax - vocation->getManaGain());
				capacity = std::max<int32_t>(0, capacity - vocation->getCapGain());
			}

			if (oldLevel != level) {
				std::ostringstream ss;
				ss << "You were downgraded from Level " << oldLevel << " to Level " << level << '.';
				sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
			}

			uint64_t currLevelExp = Player::getExpForLevel(level);
			uint64_t nextLevelExp = Player::getExpForLevel(level + 1);
			if (nextLevelExp > currLevelExp) {
				levelPercent = Player::getPercentLevel(experience - currLevelExp, nextLevelExp - currLevelExp);
			} else {
				levelPercent = 0;
			}
		}

		std::ostringstream deathType;
		deathType << "You died during ";
		if (pvpDeath) {
			deathType << "PvP.";
		} else {
			deathType << "PvE.";
		}
		sendTextMessage(MESSAGE_EVENT_ADVANCE, deathType.str());

		auto adventurerBlessingLevel = g_configManager().getNumber(ADVENTURERSBLESSING_LEVEL);
		auto willNotLoseBless = getLevel() < adventurerBlessingLevel && getVocationId() > VOCATION_NONE;

		std::string bless = getBlessingsName();
		std::ostringstream blessOutput;
		if (willNotLoseBless) {
			blessOutput << fmt::format("You still have adventurer's blessings for being level lower than {}!", adventurerBlessingLevel);
		} else {
			bless.empty() ? blessOutput << "You weren't protected with any blessings."
						  : blessOutput << "You were blessed with " << bless;

			const auto playerSkull = getSkull();
			bool hasSkull = (playerSkull == Skulls_t::SKULL_RED || playerSkull == Skulls_t::SKULL_BLACK);
			uint8_t maxBlessing = 8;
			if (!hasSkull && pvpDeath && hasBlessing(1)) {
				removeBlessing(1, 1); // Remove TOF only
			} else {
				for (int i = 2; i <= maxBlessing; i++) {
					removeBlessing(i, 1);
				}

				const auto &playerAmulet = getThing(CONST_SLOT_NECKLACE);
				bool usingAol = (playerAmulet && playerAmulet->getItem()->getID() == ITEM_AMULETOFLOSS);
				if (usingAol) {
					removeItemOfType(ITEM_AMULETOFLOSS, 1, -1);
				}
			}
		}
		sendTextMessage(MESSAGE_EVENT_ADVANCE, blessOutput.str());

		sendStats();
		sendSkills();
		sendReLoginWindow(unfairFightReduction);
		sendBlessStatus();
		lastLogout = getTimeNow();
		if (getSkull() == SKULL_BLACK) {
			health = 40;
			mana = 0;
		} else {
			health = healthMax;
			mana = manaMax;
		}

		auto it = conditions.begin(), end = conditions.end();
		while (it != end) {
			auto condition = *it;
			// isSupress block to delete spells conditions (ensures that the player cannot, for example, reset the cooldown time of the familiar and summon several)
			if (condition->isPersistent() && condition->isRemovableOnDeath()) {
				const ConditionType_t type = condition->getType();
				it = conditions.erase(it);
				trackRemovedCondition(type);

				condition->endCondition(static_self_cast<Player>());
				onEndCondition(type);
			} else {
				++it;
			}
		}
		despawn();
	} else {
		setSkillLoss(true);

		auto it = conditions.begin(), end = conditions.end();
		while (it != end) {
			auto condition = *it;
			if (condition->isPersistent()) {
				const ConditionType_t type = condition->getType();
				it = conditions.erase(it);
				trackRemovedCondition(type);

				condition->endCondition(static_self_cast<Player>());
				onEndCondition(type);
			} else {
				++it;
			}
		}

		health = healthMax;
		g_game().internalTeleport(static_self_cast<Player>(), getTemplePosition(), true);
		g_game().addCreatureHealth(static_self_cast<Player>());
		g_game().addPlayerMana(static_self_cast<Player>());
		onThink(EVENT_CREATURE_THINK_INTERVAL);
		onIdleStatus();
		sendStats();
	}

	if (getPlayerVocationEnum() == VOCATION_MONK_CIP) {
		emptyHarmony();
	}
}

bool Player::spawn() {
	setDead(false);

	const Position &pos = getLoginPosition();

	if (!g_game().map.placeCreature(pos, getPlayer(), false, true)) {
		return false;
	}

	const auto &spectators = Spectators().find<Creature>(position, true);
	for (const auto &spectator : spectators) {
		if (const auto &tmpPlayer = spectator->getPlayer()) {
			tmpPlayer->sendCreatureAppear(static_self_cast<Player>(), pos, true);
		}

		spectator->onCreatureAppear(static_self_cast<Player>(), false);
	}

	getParent()->postAddNotification(static_self_cast<Player>(), nullptr, 0);
	g_game().addCreatureCheck(static_self_cast<Player>());
	g_game().addPlayer(static_self_cast<Player>());
	static_self_cast<Player>()->onChangeZone(static_self_cast<Player>()->getZoneType());
	return true;
}

void Player::despawn() {
	if (isDead()) {
		return;
	}

	listWalkDir.clear();
	stopEventWalk();
	onWalkAborted();
	closeAllExternalContainers();
	g_game().playerSetAttackedCreature(static_self_cast<Player>()->getID(), 0);
	g_game().playerFollowCreature(static_self_cast<Player>()->getID(), 0);

	// remove check
	Game::removeCreatureCheck(static_self_cast<Player>());

	// remove from map
	const auto &tile = getTile();
	if (!tile) {
		return;
	}

	std::vector<int32_t> oldStackPosVector;

	const auto &spectators = Spectators().find<Creature>(tile->getPosition(), true);
	size_t i = 0;
	for (const auto &spectator : spectators) {
		if (const auto &player = spectator->getPlayer()) {
			oldStackPosVector.emplace_back(player->canSeeCreature(static_self_cast<Player>()) ? tile->getClientIndexOfCreature(player, getPlayer()) : -1);
		}
		if (const auto &player = spectator->getPlayer()) {
			player->sendRemoveTileThing(tile->getPosition(), oldStackPosVector[i++]);
		}

		spectator->onRemoveCreature(static_self_cast<Player>(), false);
	}

	tile->removeCreature(static_self_cast<Player>());

	getParent()->postRemoveNotification(static_self_cast<Player>(), nullptr, 0);

	g_game().removePlayer(static_self_cast<Player>());

	// show player as pending
	for (const auto &[key, player] : g_game().getPlayers()) {
		player->vip().notifyStatusChange(static_self_cast<Player>(), VipStatus_t::Pending, false);
	}

	if (m_party && g_configManager().getBoolean(LEAVE_PARTY_ON_DEATH)) {
		m_party->leaveParty(static_self_cast<Player>());
	}

	setDead(true);
}

bool Player::dropCorpse(const std::shared_ptr<Creature> &lastHitCreature, const std::shared_ptr<Creature> &mostDamageCreature, bool lastHitUnjustified, bool mostDamageUnjustified) {
	if (getZoneType() != ZONE_PVP || !Player::lastHitIsPlayer(lastHitCreature)) {
		return Creature::dropCorpse(lastHitCreature, mostDamageCreature, lastHitUnjustified, mostDamageUnjustified);
	}

	setDropLoot(true);
	return false;
}

std::shared_ptr<Item> Player::getCorpse(const std::shared_ptr<Creature> &lastHitCreature, const std::shared_ptr<Creature> &mostDamageCreature) {
	const auto &corpse = Creature::getCorpse(lastHitCreature, mostDamageCreature);
	if (corpse && corpse->getContainer()) {
		std::ostringstream ss;

		ss << "You recognize " << getNameDescription() << ". ";

		std::string responsibleName;
		std::string secondaryResponsibleName;
		bool hasOthers = false;

		if (lastHitCreature) {
			if (lastHitCreature->getPlayer()) {
				responsibleName = lastHitCreature->getNameDescription();
			} else if (auto master = lastHitCreature->getMaster(); master && master->getPlayer()) {
				responsibleName = master->getNameDescription();
			}
		}

		if (mostDamageCreature) {
			if (mostDamageCreature->getPlayer()) {
				if (responsibleName != mostDamageCreature->getNameDescription()) {
					secondaryResponsibleName = responsibleName;
					responsibleName = mostDamageCreature->getNameDescription();
				}
			} else if (auto master = mostDamageCreature->getMaster(); master && master->getPlayer()) {
				if (responsibleName != master->getNameDescription()) {
					secondaryResponsibleName = responsibleName;
					responsibleName = master->getNameDescription();
				}
			}
		}

		uint32_t inFightTicks = 5 * 60 * 1000;
		for (const auto &[creatureId, damageInfo] : damageMap) {
			const auto &[total, ticks] = damageInfo;
			if ((OTSYS_TIME() - ticks) <= inFightTicks) {
				const auto &attacker = g_game().getCreatureByID(creatureId);
				if (attacker && !attacker->getPlayer()) {
					hasOthers = true;
					break;
				}
			}
		}

		if (!responsibleName.empty()) {
			ss << getSubjectPronoun() << " " << getSubjectVerb(true) << " killed by " << responsibleName;

			if (!secondaryResponsibleName.empty()) {
				ss << " and " << secondaryResponsibleName;
			} else if (hasOthers) {
				ss << " and others";
			}
			ss << '.';
		} else if (lastHitCreature) {
			ss << getSubjectPronoun() << " " << getSubjectVerb(true) << " killed by " << lastHitCreature->getNameDescription();
			if (hasOthers) {
				ss << " and others";
			}
			ss << '.';
		} else {
			ss << "No attackers were identified.";
		}

		corpse->setAttribute(ItemAttribute_t::DESCRIPTION, ss.str());
	}
	return corpse;
}

void Player::addPzLockTicks() {
	if (hasFlag(PlayerFlags_t::NotGainInFight)) {
		return;
	}

	const auto duration = static_cast<uint32_t>(g_configManager().getNumber(PZ_LOCKED));
	const auto expiresAt = OTSYS_TIME() + duration;
	if (pzLockOnlyUntil >= expiresAt) {
		return;
	}

	pzLockOnlyUntil = expiresAt;
	pzLocked = true;
	sendIcons();
	if (pzLockEventId != 0) {
		g_dispatcher().stopEvent(pzLockEventId);
	}

	const auto &task = createPlayerTask(
		duration,
		[playerId = getID()] {
			const auto &player = g_game().getPlayerByID(playerId);
			if (!player) {
				return;
			}

			player->pzLockEventId = 0;
			if (player->hasCondition(CONDITION_INFIGHT) || player->pzLockOnlyUntil > OTSYS_TIME()) {
				return;
			}

			player->pzLockOnlyUntil = 0;
			if (player->pzLocked) {
				player->pzLocked = false;
				player->sendIcons();
			}
			if (player->getSkull() != SKULL_RED && player->getSkull() != SKULL_BLACK) {
				player->setSkull(SKULL_NONE);
			}
		},
		__FUNCTION__
	);
	pzLockEventId = g_dispatcher().scheduleEvent(task);
}

void Player::addInFightTicks(bool pzlock /*= false*/) {
	wheel().checkAbilities();

	if (hasFlag(PlayerFlags_t::NotGainInFight)) {
		return;
	}

	if (pzlock) {
		pzLockOnlyUntil = 0;
		pzLocked = true;
		sendIcons();
	}

	updateImbuementTrackerStats();

	safeCall([this] {
		addCondition(Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_INFIGHT, g_configManager().getNumber(PZ_LOCKED)));
	});
}

void Player::setDailyReward(uint8_t reward) {
	this->isDailyReward = reward;
}

void Player::removeList() {
	g_game().removePlayer(static_self_cast<Player>());

	for (const auto &[key, player] : g_game().getPlayers()) {
		player->vip().notifyStatusChange(static_self_cast<Player>(), VipStatus_t::Offline);
	}
}

void Player::addList() {
	for (const auto &[key, player] : g_game().getPlayers()) {
		player->vip().notifyStatusChange(static_self_cast<Player>(), vip().getStatus());
	}

	g_game().addPlayer(static_self_cast<Player>());
}

void Player::removePlayer(bool displayEffect, bool forced /*= true*/) {
	setAttackedCreature(nullptr);
	g_creatureEvents().playerLogout(static_self_cast<Player>());
	if (client) {
		client->logout(displayEffect, forced);
	} else {
		g_game().removeCreature(static_self_cast<Player>());
	}
}

uint64_t Player::getExpForLevel(const uint32_t level) {
	return (((level - 6ULL) * level + 17ULL) * level - 12ULL) / 6ULL * 100ULL;
}

uint16_t Player::getStaminaMinutes() const {
	return staminaMinutes;
}

void Player::sendItemsPrice() const {
	if (client) {
		client->sendItemsPrice();
	}
}

void Player::sendForgingData() const {
	if (client) {
		client->sendForgingData();
	}
}

bool Player::hasCapacity(const std::shared_ptr<Item> &item, uint32_t count) const {
	if (hasFlag(PlayerFlags_t::CannotPickupItem)) {
		return false;
	}

	if (hasFlag(PlayerFlags_t::HasInfiniteCapacity) || item->getTopParent().get() == this) {
		return true;
	}

	uint32_t itemWeight = item->getContainer() != nullptr ? item->getWeight() : item->getBaseWeight();
	if (item->isStackable()) {
		itemWeight *= count;
	}
	return itemWeight <= getFreeCapacity();
}

ReturnValue Player::queryAdd(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> &) {
	const auto &item = thing->getItem();
	if (item == nullptr) {
		g_logger().error("[Player::queryAdd] - Item is nullptr");
		return RETURNVALUE_NOTPOSSIBLE;
	}
	if (item->hasOwner() && !item->isOwner(getPlayer())) {
		return RETURNVALUE_ITEMISNOTYOURS;
	}

	const bool childIsOwner = hasBitSet(FLAG_CHILDISOWNER, flags);
	if (childIsOwner) {
		// a child container is querying the player, just check if enough capacity
		const bool skipLimit = hasBitSet(FLAG_NOLIMIT, flags);
		if (skipLimit || hasCapacity(item, count)) {
			return RETURNVALUE_NOERROR;
		}
		return RETURNVALUE_NOTENOUGHCAPACITY;
	}

	if (!item->isPickupable()) {
		return RETURNVALUE_CANNOTPICKUP;
	}

	ReturnValue ret = RETURNVALUE_NOERROR;

	const int32_t &slotPosition = item->getSlotPosition();

	bool allowPutItemsOnAmmoSlot = g_configManager().getBoolean(ENABLE_PLAYER_PUT_ITEM_IN_AMMO_SLOT);
	if (allowPutItemsOnAmmoSlot && index == CONST_SLOT_AMMO) {
		ret = RETURNVALUE_NOERROR;
	} else {
		if ((slotPosition & SLOTP_HEAD) || (slotPosition & SLOTP_NECKLACE) || (slotPosition & SLOTP_BACKPACK) || (slotPosition & SLOTP_ARMOR) || (slotPosition & SLOTP_LEGS) || (slotPosition & SLOTP_FEET) || (slotPosition & SLOTP_RING)) {
			ret = RETURNVALUE_CANNOTBEDRESSED;
		} else if (slotPosition & SLOTP_TWO_HAND) {
			ret = RETURNVALUE_PUTTHISOBJECTINBOTHHANDS;
		} else if ((slotPosition & SLOTP_RIGHT) || (slotPosition & SLOTP_LEFT)) {
			ret = RETURNVALUE_CANNOTBEDRESSED;
		}
	}

	switch (index) {
		case CONST_SLOT_HEAD: {
			if (slotPosition & SLOTP_HEAD) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_NECKLACE: {
			if (slotPosition & SLOTP_NECKLACE) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_BACKPACK: {
			if (slotPosition & SLOTP_BACKPACK) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_ARMOR: {
			if (slotPosition & SLOTP_ARMOR) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_RIGHT: {
			if (slotPosition & SLOTP_RIGHT) {
				if (item->getWeaponType() != WEAPON_SHIELD && !item->isQuiver()) {
					ret = RETURNVALUE_CANNOTBEDRESSED;
				} else {
					const auto &leftItem = inventory[CONST_SLOT_LEFT];
					if (leftItem) {
						if ((leftItem->getSlotPosition() | slotPosition) & SLOTP_TWO_HAND) {
							if (item->isQuiver() && leftItem->getWeaponType() == WEAPON_DISTANCE) {
								ret = RETURNVALUE_NOERROR;
							} else {
								ret = RETURNVALUE_BOTHHANDSNEEDTOBEFREE;
							}
						} else {
							ret = RETURNVALUE_NOERROR;
						}
					} else {
						ret = RETURNVALUE_NOERROR;
					}
				}
			} else if (slotPosition & SLOTP_TWO_HAND) {
				ret = RETURNVALUE_CANNOTBEDRESSED;
			} else if (inventory[CONST_SLOT_LEFT]) {
				const auto &leftItem = inventory[CONST_SLOT_LEFT];
				const WeaponType_t type = item->getWeaponType();
				const WeaponType_t leftType = leftItem ? leftItem->getWeaponType() : WEAPON_NONE;
				if (leftItem && leftItem->getSlotPosition() & SLOTP_TWO_HAND) {
					ret = RETURNVALUE_DROPTWOHANDEDITEM;
				} else if (leftItem && item == leftItem && count == item->getItemCount()) {
					ret = RETURNVALUE_NOERROR;
				} else if (leftType == WEAPON_SHIELD && type == WEAPON_SHIELD) {
					ret = RETURNVALUE_CANONLYUSEONESHIELD;
				} else if (leftType == WEAPON_NONE || type == WEAPON_NONE || leftType == WEAPON_SHIELD || leftType == WEAPON_AMMO || type == WEAPON_SHIELD || type == WEAPON_AMMO) {
					ret = RETURNVALUE_NOERROR;
				} else {
					ret = RETURNVALUE_CANONLYUSEONEWEAPON;
				}
			} else {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_LEFT: {
			if (item->isQuiver()) {
				ret = RETURNVALUE_CANNOTBEDRESSED;
			} else if (slotPosition & SLOTP_TWO_HAND) {
				if (inventory[CONST_SLOT_RIGHT]) {
					const WeaponType_t type = item->getWeaponType();
					// Allow equip bow when quiver is in SLOT_RIGHT
					if (type == WEAPON_DISTANCE && inventory[CONST_SLOT_RIGHT]->isQuiver()) {
						ret = RETURNVALUE_NOERROR;
					} else {
						ret = RETURNVALUE_BOTHHANDSNEEDTOBEFREE;
					}
				} else {
					ret = RETURNVALUE_NOERROR;
				}
			} else if (slotPosition & SLOTP_LEFT) {
				const WeaponType_t type = item->getWeaponType();
				if (type == WEAPON_NONE || type == WEAPON_SHIELD || type == WEAPON_AMMO) {
					ret = RETURNVALUE_CANNOTBEDRESSED;
				} else {
					ret = RETURNVALUE_NOERROR;
				}
			} else if (inventory[CONST_SLOT_RIGHT]) {
				const auto &rightItem = inventory[CONST_SLOT_RIGHT];
				const WeaponType_t type = item->getWeaponType();
				const WeaponType_t rightType = rightItem ? rightItem->getWeaponType() : WEAPON_NONE;

				if (rightItem && rightItem->getSlotPosition() & SLOTP_TWO_HAND) {
					ret = RETURNVALUE_DROPTWOHANDEDITEM;
				} else if (rightItem && item == rightItem && count == item->getItemCount()) {
					ret = RETURNVALUE_NOERROR;
				} else if (rightType == WEAPON_SHIELD && type == WEAPON_SHIELD) {
					ret = RETURNVALUE_CANONLYUSEONESHIELD;
				} else if (rightType == WEAPON_NONE || type == WEAPON_NONE || rightType == WEAPON_SHIELD || rightType == WEAPON_AMMO || type == WEAPON_SHIELD || type == WEAPON_AMMO) {
					ret = RETURNVALUE_NOERROR;
				} else {
					ret = RETURNVALUE_CANONLYUSEONEWEAPON;
				}
			} else {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_LEGS: {
			if (slotPosition & SLOTP_LEGS) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_FEET: {
			if (slotPosition & SLOTP_FEET) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_RING: {
			if (slotPosition & SLOTP_RING) {
				ret = RETURNVALUE_NOERROR;
			}
			break;
		}

		case CONST_SLOT_AMMO: {
			if (allowPutItemsOnAmmoSlot) {
				ret = RETURNVALUE_NOERROR;
			} else {
				if ((slotPosition & SLOTP_AMMO)) {
					ret = RETURNVALUE_NOERROR;
				}
			}
			break;
		}

		case CONST_SLOT_WHEREEVER:
		case -1:
			ret = RETURNVALUE_NOTENOUGHROOM;
			break;

		default:
			ret = RETURNVALUE_NOTPOSSIBLE;
			break;
	}

	if (ret == RETURNVALUE_NOERROR || ret == RETURNVALUE_NOTENOUGHROOM) {
		// need an exchange with source?
		const auto &inventoryItem = getInventoryItem(static_cast<Slots_t>(index));
		if (inventoryItem && (!inventoryItem->isStackable() || inventoryItem->getID() != item->getID())) {
			return RETURNVALUE_NEEDEXCHANGE;
		}

		// check if enough capacity
		if (!hasCapacity(item, count)) {
			return RETURNVALUE_NOTENOUGHCAPACITY;
		}

		if (!g_moveEvents().onPlayerEquip(getPlayer(), item, static_cast<Slots_t>(index), true)) {
			return RETURNVALUE_CANNOTBEDRESSED;
		}
	}

	return ret;
}

ReturnValue Player::queryMaxCount(int32_t index, const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t &maxQueryCount, uint32_t flags) {
	const auto &item = thing->getItem();
	if (item == nullptr) {
		maxQueryCount = 0;
		return RETURNVALUE_NOTPOSSIBLE;
	}

	if (index == INDEX_WHEREEVER) {
		uint32_t totalSpace = 0;
		for (int32_t slotIndex = CONST_SLOT_FIRST; slotIndex <= CONST_SLOT_LAST; ++slotIndex) {
			const auto &inventoryItem = inventory[slotIndex];
			if (inventoryItem) {
				if (const auto &subContainer = inventoryItem->getContainer()) {
					uint32_t queryCount = 0;
					subContainer->queryMaxCount(INDEX_WHEREEVER, item, item->getItemCount(), queryCount, flags);
					totalSpace += queryCount;

					// iterate through all items, including sub-containers (deep search)
					for (ContainerIterator it = subContainer->iterator(); it.hasNext(); it.advance()) {
						if (const auto &tmpContainer = (*it)->getContainer()) {
							queryCount = 0;
							tmpContainer->queryMaxCount(INDEX_WHEREEVER, item, item->getItemCount(), queryCount, flags);
							totalSpace += queryCount;
						}
					}
				} else if (inventoryItem->isStackable() && item->equals(inventoryItem) && inventoryItem->getItemCount() < inventoryItem->getStackSize()) {
					const uint32_t remainder = (inventoryItem->getStackSize() - inventoryItem->getItemCount());

					if (queryAdd(slotIndex, item, remainder, flags) == RETURNVALUE_NOERROR) {
						totalSpace += remainder;
					}
				}
			} else if (queryAdd(slotIndex, item, item->getItemCount(), flags) == RETURNVALUE_NOERROR) { // empty slot
				if (item->isStackable()) {
					totalSpace += item->getStackSize();
				} else {
					++totalSpace;
				}
			}
		}

		maxQueryCount = totalSpace;
	} else {
		std::shared_ptr<Item> destItem = nullptr;

		const auto &destThing = getThing(index);
		if (destThing) {
			destItem = destThing->getItem();
		}

		if (destItem) {
			if (destItem->isStackable() && item->equals(destItem) && destItem->getItemCount() < destItem->getStackSize()) {
				maxQueryCount = destItem->getStackSize() - destItem->getItemCount();
			} else {
				maxQueryCount = 0;
			}
		} else if (queryAdd(index, item, count, flags) == RETURNVALUE_NOERROR) { // empty slot
			if (item->isStackable()) {
				maxQueryCount = item->getStackSize();
			} else {
				maxQueryCount = 1;
			}

			return RETURNVALUE_NOERROR;
		}
	}

	if (maxQueryCount < count) {
		return RETURNVALUE_NOTENOUGHROOM;
	}
	return RETURNVALUE_NOERROR;
}

ReturnValue Player::queryRemove(const std::shared_ptr<Thing> &thing, uint32_t count, uint32_t flags, const std::shared_ptr<Creature> & /*= nullptr */) {
	const int32_t index = getThingIndex(thing);
	if (index == -1) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	const auto &item = thing->getItem();
	if (item == nullptr) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	if (count == 0 || (item->isStackable() && count > item->getItemCount())) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	if (!item->isMovable() && !hasBitSet(FLAG_IGNORENOTMOVABLE, flags)) {
		return RETURNVALUE_NOTMOVABLE;
	}

	return RETURNVALUE_NOERROR;
}

std::shared_ptr<Cylinder> Player::queryDestination(int32_t &index, const std::shared_ptr<Thing> &thing, std::shared_ptr<Item> &destItem, uint32_t &flags) {
	const auto &thisPlayer = getPlayer();
	if (index == 0 /*drop to capacity window*/ || index == INDEX_WHEREEVER) {
		destItem = nullptr;

		const auto &item = thing->getItem();
		if (!item) {
			return thisPlayer;
		}

		const bool autoStack = !(flags & FLAG_IGNOREAUTOSTACK);
		const bool isStackable = item->isStackable();

		std::vector<std::shared_ptr<Container>> containers;

		for (uint32_t slotIndex = CONST_SLOT_FIRST; slotIndex <= CONST_SLOT_AMMO; ++slotIndex) {
			std::shared_ptr<Item> inventoryItem = inventory[slotIndex];
			if (inventoryItem) {
				if (inventoryItem == tradeItem) {
					continue;
				}

				if (inventoryItem == item) {
					continue;
				}

				if (autoStack && isStackable) {
					// try find an already existing item to stack with
					if (queryAdd(slotIndex, item, item->getItemCount(), 0) == RETURNVALUE_NOERROR) {
						if (inventoryItem->equals(item) && inventoryItem->getItemCount() < inventoryItem->getStackSize()) {
							index = slotIndex;
							destItem = inventoryItem;
							return thisPlayer;
						}
					}

					if (const auto &subContainer = inventoryItem->getContainer()) {
						containers.push_back(subContainer);
					}
				} else if (const auto &subContainer = inventoryItem->getContainer()) {
					containers.push_back(subContainer);
				}
			} else if (queryAdd(slotIndex, item, item->getItemCount(), flags) == RETURNVALUE_NOERROR) { // empty slot
				index = slotIndex;
				destItem = nullptr;
				return thisPlayer;
			}
		}

		size_t i = 0;
		while (i < containers.size()) {
			std::shared_ptr<Container> tmpContainer = containers[i++];
			if (!autoStack || !isStackable) {
				const uint32_t containerCapacity = tmpContainer->capacity();
				const uint32_t containerSize = tmpContainer->size();

				// Avoid underflow in the loop below
				if (containerSize >= containerCapacity) {
					continue;
				}

				for (uint32_t pos = 0; pos < containerCapacity; ++pos) {
					auto rv = tmpContainer->queryAdd(pos, item, item->getItemCount(), flags);
					if (rv == RETURNVALUE_NOERROR) {
						index = pos;
						destItem = nullptr;
						return tmpContainer;
					}
				}

				for (const auto &tmpContainerItem : tmpContainer->getItemList()) {
					if (const auto &subContainer = tmpContainerItem->getContainer()) {
						containers.push_back(subContainer);
					}
				}

				continue;
			}

			uint32_t n = 0;

			for (const std::shared_ptr<Item> &tmpItem : tmpContainer->getItemList()) {
				if (tmpItem == tradeItem) {
					continue;
				}

				if (tmpItem == item) {
					continue;
				}

				// try find an already existing item to stack with
				if (tmpItem->equals(item) && tmpItem->getItemCount() < tmpItem->getStackSize()) {
					index = n;
					destItem = tmpItem;
					return tmpContainer;
				}

				if (const auto &subContainer = tmpItem->getContainer()) {
					containers.push_back(subContainer);
				}

				n++;
			}

			if (n < tmpContainer->capacity() && tmpContainer->queryAdd(n, item, item->getItemCount(), flags) == RETURNVALUE_NOERROR) {
				index = n;
				destItem = nullptr;
				return tmpContainer;
			}
		}

		return thisPlayer;
	}

	std::shared_ptr<Thing> destThing = getThing(index);
	if (destThing) {
		destItem = destThing->getItem();
	}

	std::shared_ptr<Item> item = thing->getItem();
	bool movingAmmoToQuiver = item && destItem && destItem->isQuiver() && item->isAmmo();
	// force shield any slot right to player cylinder
	if (index == CONST_SLOT_RIGHT && !movingAmmoToQuiver) {
		return thisPlayer;
	}

	std::shared_ptr<Cylinder> subCylinder = std::dynamic_pointer_cast<Cylinder>(destThing);
	if (subCylinder) {
		index = INDEX_WHEREEVER;
		destItem = nullptr;
		return subCylinder;
	} else {
		return thisPlayer;
	}
}

void Player::addThing(int32_t index, const std::shared_ptr<Thing> &thing) {
	if (!thing) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	if (index < CONST_SLOT_FIRST || index > CONST_SLOT_LAST) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	const auto &item = thing->getItem();
	if (!item) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	item->setParent(static_self_cast<Player>());
	inventory[index] = item;

	// send to client
	sendInventoryItem(static_cast<Slots_t>(index), item);
}

void Player::updateThing(const std::shared_ptr<Thing> &thing, uint16_t itemId, uint32_t count) {
	int32_t index = getThingIndex(thing);
	if (index == -1) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	const auto &item = thing->getItem();
	if (!item) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	item->setID(itemId);
	item->setSubType(count);

	// send to client
	sendInventoryItem(static_cast<Slots_t>(index), item);

	// event methods
	onUpdateInventoryItem(item, item);
}

void Player::replaceThing(uint32_t index, const std::shared_ptr<Thing> &thing) {
	if (index > CONST_SLOT_LAST) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	const auto &oldItem = getInventoryItem(static_cast<Slots_t>(index));
	if (!oldItem) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	const auto &item = thing->getItem();
	if (!item) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	// send to client
	sendInventoryItem(static_cast<Slots_t>(index), item);

	// event methods
	onUpdateInventoryItem(oldItem, item);

	item->setParent(static_self_cast<Player>());

	inventory[index] = item;
}

void Player::removeThing(const std::shared_ptr<Thing> &thing, uint32_t count) {
	const auto &item = thing->getItem();
	if (!item) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	int32_t index = getThingIndex(thing);
	if (index == -1) {
		return /*RETURNVALUE_NOTPOSSIBLE*/;
	}

	if (item->isStackable()) {
		if (count == item->getItemCount()) {
			// send change to client
			sendInventoryItem(static_cast<Slots_t>(index), nullptr);

			// event methods
			onRemoveInventoryItem(item);

			item->resetParent();
			inventory[index] = nullptr;
		} else {
			const auto newCount = static_cast<uint8_t>(std::max<int32_t>(0, item->getItemCount() - count));
			item->setItemCount(newCount);

			// send change to client
			sendInventoryItem(static_cast<Slots_t>(index), item);

			// event methods
			onUpdateInventoryItem(item, item);
		}
	} else {
		// send change to client
		sendInventoryItem(static_cast<Slots_t>(index), nullptr);

		// event methods
		onRemoveInventoryItem(item);

		item->resetParent();
		inventory[index] = nullptr;
	}
}

int32_t Player::getThingIndex(const std::shared_ptr<Thing> &thing) const {
	for (uint8_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		if (inventory[i] == thing) {
			return i;
		}
	}
	return -1;
}

size_t Player::getFirstIndex() const {
	return CONST_SLOT_FIRST;
}

size_t Player::getLastIndex() const {
	return CONST_SLOT_LAST + 1;
}

uint32_t Player::getItemTypeCount(uint16_t itemId, int32_t subType /*= -1*/) const {
	return getItemTypeCount(itemId, subType, false, false);
}

uint32_t Player::getItemTypeCount(uint16_t itemId, int32_t subType, bool ignoreEquipped, bool ignoreStoreInbox) const {
	uint32_t count = 0;
	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; i++) {
		if (ignoreStoreInbox && i == CONST_SLOT_STORE_INBOX) {
			continue;
		}
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		if (!ignoreEquipped && item->getID() == itemId) {
			count += Item::countByType(item, subType);
		}

		if (const auto &container = item->getContainer()) {
			for (ContainerIterator it = container->iterator(); it.hasNext(); it.advance()) {
				if ((*it)->getID() == itemId) {
					count += Item::countByType(*it, subType);
				}
			}
		}
	}
	return count;
}

bool Player::processStashItem(const std::shared_ptr<Item> &item, uint16_t itemCount, uint16_t &refreshDepotSearchOnItem) {
	if (!item) {
		return false;
	}

	if (!item->isItemStorable()) {
		return false;
	}

	const auto &selfPlayer = static_self_cast<Player>();
	for (int i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &inventoryItem = inventory[i];
		if (!inventoryItem) {
			continue;
		}

		if (inventoryItem == item) {
			if (!item->isStackable() || itemCount >= item->getItemCount()) {
				if (g_moveEvents().onPlayerDeEquip(selfPlayer, item, static_cast<Slots_t>(i)) == 0) {
					return false;
				}
			}
		}
	}

	const uint16_t iteratorCID = item->getID();
	bool success = false;

	if (const auto &player = item->getHoldingPlayer()) {
		if (player == selfPlayer) {
			success = (removeItem(item, itemCount) == RETURNVALUE_NOERROR);
		}
	} else {
		if (const auto &parent = item->getParent()) {
			const auto &parentItem = parent->getItem();
			if (parentItem && parentItem->getID() == ITEM_BROWSEFIELD) {
				const auto &parentTile = parent->getTile();
				if (parentTile) {
					parentTile->removeThing(item, itemCount);
				}
			} else {
				parent->removeThing(item, itemCount);
			}
			success = true;
		}
	}

	if (success) {
		addItemOnStash(iteratorCID, itemCount);
		if (isDepotSearchOpenOnItem(iteratorCID)) {
			refreshDepotSearchOnItem = iteratorCID;
		}
	}

	return success;
}

void Player::stashContainer(const StashContainerList &itemDict) {
	StashItemList stashItemDict; // ItemID - Count
	for (const auto &[item, itemCount] : itemDict) {
		if (!item) {
			continue;
		}

		stashItemDict[item->getID()] = itemCount;
	}

	for (const auto &[itemId, itemCount] : getStashItems()) {
		if (!stashItemDict[itemId]) {
			stashItemDict[itemId] = itemCount;
		} else {
			stashItemDict[itemId] += itemCount;
		}
	}

	uint16_t refreshDepotSearchOnItem = 0;

	uint32_t totalStowed = 0;
	for (const auto &[item, itemCount] : itemDict) {
		if (!item) {
			continue;
		}
		if (processStashItem(item, itemCount, refreshDepotSearchOnItem)) {
			totalStowed += itemCount;
		}
	}

	updateState();

	if (totalStowed == 0) {
		sendCancelMessage("Sorry, not possible.");
		return;
	}

	sendStats();
	sendInventoryIds();

	std::ostringstream retString;
	retString << "Stowed " << totalStowed << " object" << (totalStowed > 1 ? "s." : ".");
	if (moved) {
		retString << " Moved " << movedItems << " object" << (movedItems > 1 ? "s." : ".");
		movedItems = 0;
	}
	sendTextMessage(MESSAGE_STATUS, retString.str());

	// Refresh depot search window if necessary
	if (refreshDepotSearchOnItem != 0) {
		requestDepotSearchItem(refreshDepotSearchOnItem, 0);
	}
}

bool Player::removeItemOfType(uint16_t itemId, uint32_t amount, int32_t subType, bool ignoreEquipped /* = false*/, bool ignoreStoreInbox /* = false*/) const {
	if (amount == 0) {
		return true;
	}

	std::vector<std::shared_ptr<Item>> itemList;

	uint32_t count = 0;
	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; i++) {
		if (ignoreStoreInbox && i == CONST_SLOT_STORE_INBOX) {
			continue;
		}
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		if (!ignoreEquipped && item->getID() == itemId) {
			count += appendMatchingItem(item, itemId, subType, itemList);
			if (count >= amount) {
				g_game().internalRemoveItems(itemList, amount, Item::items[itemId].stackable);
				return true;
			}
			continue;
		}

		const auto &container = item->getContainer();
		if (!container) {
			continue;
		}

		for (ContainerIterator it = container->iterator(); it.hasNext(); it.advance()) {
			count += appendMatchingItem(*it, itemId, subType, itemList);
			if (count >= amount) {
				g_game().internalRemoveItems(itemList, amount, Item::items[itemId].stackable);
				return true;
			}
		}
	}

	return false;
}

bool Player::hasItemCountById(uint16_t itemId, uint32_t itemAmount, bool checkStash) const {
	uint32_t newCount = 0;
	// Check items from inventory
	for (const auto &item : getAllInventoryItems()) {
		if (!item || item->getID() != itemId) {
			continue;
		}

		newCount += item->getItemCount();
	}

	// Check items from stash
	for (StashItemList stashToSend = getStashItems();
	     const auto &[stashItemId, itemCount] : stashToSend) {
		if (!checkStash) {
			break;
		}

		if (stashItemId == itemId) {
			newCount += itemCount;
		}
	}

	return newCount >= itemAmount;
}

bool Player::removeItemCountById(uint16_t itemId, uint32_t itemAmount, bool removeFromStash /* = true*/) {
	// Here we guarantee that the player has at least the necessary amount of items he needs, if not, we return
	if (!hasItemCountById(itemId, itemAmount, removeFromStash)) {
		return false;
	}

	BatchUpdate batchUpdate(getPlayer());
	std::unordered_set<Container*> batchedContainers;
	uint32_t amountToRemove = itemAmount;
	// Check items from inventory
	for (const auto &item : getAllInventoryItems()) {
		if (!item || item->getID() != itemId) {
			continue;
		}

		if (const auto &parent = item->getParent()) {
			if (const auto &container = parent->getContainer()) {
				if (batchedContainers.emplace(container.get()).second) {
					batchUpdate.add(container);
				}
			}
		}

		// If the item quantity is already needed, remove the quantity and stop the loop
		if (item->getItemAmount() >= amountToRemove) {
			g_game().internalRemoveItem(item, amountToRemove);
			return true;
		}

		// If not, we continue removing items and checking the next slot.
		const auto removedAmount = item->getItemAmount();
		g_game().internalRemoveItem(item);
		amountToRemove -= removedAmount;
	}

	// If there are not enough items in the inventory, we will remove the remaining from stash
	if (removeFromStash && amountToRemove > 0 && withdrawItem(itemId, amountToRemove)) {
		return true;
	}

	return false;
}

void Player::addItemOnStash(uint16_t itemId, uint32_t amount) {
	const auto it = stashItems.find(itemId);
	if (it != stashItems.end()) {
		stashItems[itemId] += amount;
		return;
	}

	stashItems[itemId] = amount;
}

uint32_t Player::getStashItemCount(uint16_t itemId) const {
	const auto it = stashItems.find(itemId);
	if (it != stashItems.end()) {
		return it->second;
	}
	return 0;
}

bool Player::withdrawItem(uint16_t itemId, uint32_t amount) {
	const auto it = stashItems.find(itemId);
	if (it != stashItems.end()) {
		if (it->second > amount) {
			stashItems[itemId] -= amount;
		} else if (it->second == amount) {
			stashItems.erase(itemId);
		} else {
			return false;
		}
		return true;
	}
	return false;
}

StashItemList Player::getStashItems() const {
	return stashItems;
}

uint32_t Player::getBaseCapacity() const {
	if (hasFlag(PlayerFlags_t::CannotPickupItem)) {
		return 0;
	}
	if (hasFlag(PlayerFlags_t::HasInfiniteCapacity)) {
		return std::numeric_limits<uint32_t>::max();
	}
	return capacity;
}

uint32_t Player::getCapacity() const {
	if (hasFlag(PlayerFlags_t::CannotPickupItem)) {
		return 0;
	}
	if (hasFlag(PlayerFlags_t::HasInfiniteCapacity)) {
		return std::numeric_limits<uint32_t>::max();
	}
	return capacity + bonusCapacity + varStats[STAT_CAPACITY] + (m_wheelPlayer.getStat(WheelStat_t::CAPACITY) * 100);
}

uint32_t Player::getBonusCapacity() const {
	if (hasFlag(PlayerFlags_t::CannotPickupItem) || hasFlag(PlayerFlags_t::HasInfiniteCapacity)) {
		return std::numeric_limits<uint32_t>::max();
	}
	return bonusCapacity;
}

uint32_t Player::getFreeCapacity() const {
	if (hasFlag(PlayerFlags_t::CannotPickupItem)) {
		return 0;
	} else if (hasFlag(PlayerFlags_t::HasInfiniteCapacity)) {
		return std::numeric_limits<uint32_t>::max();
	} else {
		return std::max<int32_t>(0, getCapacity() - inventoryWeight);
	}
}

ItemsTierCountList Player::getInventoryItemsId(bool ignoreStoreInbox /* false */) const {
	ItemsTierCountList inventoryCache;

	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; i++) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		const bool isStoreInbox = item->getID() == ITEM_STORE_INBOX;

		if (!isStoreInbox) {
			inventoryCache[{ item->getID(), item->getTier() }] += item->getItemAmount();
		}

		const auto &container = item->getContainer();
		if (container && (!isStoreInbox || !ignoreStoreInbox)) {
			for (const auto &containerItem : container->getItems(true)) {
				if (!containerItem) {
					continue;
				}

				inventoryCache[{ containerItem->getID(), containerItem->getTier() }] += containerItem->getItemAmount();
			}
		}
	}

	return inventoryCache;
}

/*******************************************************************************
 * Hazard system
 ******************************************************************************/
// Parser

void Player::parseAttackRecvHazardSystem(CombatDamage &damage, const std::shared_ptr<Monster> &monster) {
	if (!monster || !monster->getHazard()) {
		return;
	}

	if (!g_configManager().getBoolean(TOGGLE_HAZARDSYSTEM)) {
		return;
	}

	if (damage.primary.type == COMBAT_HEALING) {
		return;
	}

	auto points = getHazardSystemPoints();
	if (m_party) {
		for (const auto &partyMember : m_party->getMembers()) {
			if (partyMember && partyMember->getHazardSystemPoints() < points) {
				points = partyMember->getHazardSystemPoints();
			}
		}

		if (m_party->getLeader() && m_party->getLeader()->getHazardSystemPoints() < points) {
			points = m_party->getLeader()->getHazardSystemPoints();
		}
	}

	if (points == 0) {
		return;
	}

	uint16_t stage = 0;
	auto chance = static_cast<uint16_t>(normal_random(1, 10000));
	auto critChance = g_configManager().getNumber(HAZARD_CRITICAL_CHANCE);
	// Critical chance
	if (monster->getHazardSystemCrit() && (lastHazardSystemCriticalHit + g_configManager().getNumber(HAZARD_CRITICAL_INTERVAL)) <= OTSYS_TIME() && chance <= critChance && !damage.critical) {
		damage.critical = true;
		damage.extension = true;
		damage.exString = "(Hazard)";

		stage = (points - 1) * static_cast<uint16_t>(g_configManager().getNumber(HAZARD_CRITICAL_MULTIPLIER));
		damage.primary.value += static_cast<int32_t>(std::ceil((static_cast<double>(damage.primary.value) * (5000 + stage)) / 10000));
		damage.secondary.value += static_cast<int32_t>(std::ceil((static_cast<double>(damage.secondary.value) * (5000 + stage)) / 10000));
		lastHazardSystemCriticalHit = OTSYS_TIME();
	}

	// To prevent from punish the player twice with critical + damage boost, just uncomment code from the if
	if (monster->getHazardSystemDamageBoost() /* && !damage.critical*/) {
		stage = points * static_cast<uint16_t>(g_configManager().getNumber(HAZARD_DAMAGE_MULTIPLIER));
		if (stage != 0) {
			damage.extension = true;
			damage.exString = "(Hazard)";
			damage.primary.value += static_cast<int32_t>(std::ceil((static_cast<double>(damage.primary.value) * stage) / 10000));
			if (damage.secondary.value != 0) {
				damage.secondary.value += static_cast<int32_t>(std::ceil((static_cast<double>(damage.secondary.value) * stage) / 10000));
			}
		}
	}
}

void Player::parseAttackDealtHazardSystem(CombatDamage &damage, const std::shared_ptr<Monster> &monster) const {
	if (!g_configManager().getBoolean(TOGGLE_HAZARDSYSTEM)) {
		return;
	}

	if (!monster || !monster->getHazard()) {
		return;
	}

	if (damage.primary.type == COMBAT_HEALING) {
		return;
	}

	auto points = getHazardSystemPoints();
	if (m_party) {
		for (const auto &partyMember : m_party->getMembers()) {
			if (partyMember && partyMember->getHazardSystemPoints() < points) {
				points = partyMember->getHazardSystemPoints();
			}
		}

		if (m_party->getLeader() && m_party->getLeader()->getHazardSystemPoints() < points) {
			points = m_party->getLeader()->getHazardSystemPoints();
		}
	}

	if (points == 0) {
		return;
	}

	// Dodge chance
	uint16_t stage;
	if (monster->getHazardSystemDodge()) {
		stage = points * g_configManager().getNumber(HAZARD_DODGE_MULTIPLIER);
		auto chance = static_cast<uint16_t>(normal_random(1, 10000));
		if (chance <= stage) {
			damage.primary.value = 0;
			damage.secondary.value = 0;
			damage.hazardDodge = true;
			return;
		}
	}
	if (monster->getHazardSystemDefenseBoost()) {
		stage = points * static_cast<uint16_t>(g_configManager().getNumber(HAZARD_DEFENSE_MULTIPLIER));
		if (stage != 0) {
			damage.exString = fmt::format("(hazard -{}%)", stage / 100.);
			damage.primary.value -= static_cast<int32_t>(std::ceil((static_cast<double>(damage.primary.value) * stage) / 10000));
			if (damage.secondary.value != 0) {
				damage.secondary.value -= static_cast<int32_t>(std::ceil((static_cast<double>(damage.secondary.value) * stage) / 10000));
			}
		}
	}
}

// Points get:
// Points increase:
void Player::setHazardSystemPoints(int32_t count) {
	if (!g_configManager().getBoolean(TOGGLE_HAZARDSYSTEM)) {
		return;
	}
	addStorageValue(STORAGEVALUE_HAZARDCOUNT, std::max<int32_t>(0, std::min<int32_t>(0xFFFF, count)), true);
	reloadHazardSystemPointsCounter = true;
	if (count > 0) {
		setIcon("hazard", CreatureIcon(CreatureIconQuests_t::Hazard, count));
	} else {
		removeIcon("hazard");
	}
}

uint16_t Player::getHazardSystemPoints() const {
	const int32_t points = getStorageValue(STORAGEVALUE_HAZARDCOUNT);
	if (points <= 0) {
		return 0;
	}
	return static_cast<uint16_t>(std::max<int32_t>(0, std::min<int32_t>(0xFFFF, points)));
}

// Concoction system

void Player::updateConcoction(uint16_t itemId, uint32_t timeLeft) {
	if (timeLeft == 0) {
		activeConcoctions.erase(itemId);
	} else {
		activeConcoctions[itemId] = timeLeft;
	}
}

void Player::updateConcoctionCooldown(uint16_t itemId, uint64_t expiresAt) {
	if (itemId == 0 || expiresAt == 0) {
		concoctionCooldowns.erase(itemId);
	} else {
		concoctionCooldowns[itemId] = expiresAt;
	}
}

const std::map<uint16_t, uint32_t> &Player::getActiveConcoctions() const {
	return activeConcoctions;
}

const std::map<uint16_t, uint64_t> &Player::getConcoctionCooldowns() const {
	return concoctionCooldowns;
}

bool Player::isConcoctionActive(Concoction_t concotion) const {
	const auto itemId = static_cast<uint16_t>(concotion);
	if (!activeConcoctions.contains(itemId)) {
		return false;
	}
	const auto timeLeft = activeConcoctions.at(itemId);
	return timeLeft > 0;
}

// Food system
void Player::updateFood(uint16_t itemId, uint32_t timeLeft) {
	if (timeLeft == 0) {
		[[maybe_unused]] auto erased = m_activeFoods.erase(itemId);
	} else {
		m_activeFoods[itemId] = timeLeft;
	}
}

const std::map<uint16_t, uint32_t> &Player::getActiveFoods() const {
	return m_activeFoods;
}

bool Player::isFoodActive(uint16_t itemId) const {
	if (auto it = m_activeFoods.find(itemId); it != m_activeFoods.end()) {
		return it->second > 0;
	}
	return false;
}

bool Player::checkAutoLoot(bool isBoss) const {
	if (!g_configManager().getBoolean(AUTOLOOT)) {
		return false;
	}
	if (g_configManager().getBoolean(VIP_SYSTEM_ENABLED) && g_configManager().getBoolean(VIP_AUTOLOOT_VIP_ONLY) && !isVip()) {
		return false;
	}

	auto featureKV = kv()->scoped("features")->get("autoloot");
	auto value = featureKV.has_value() ? featureKV->getNumber() : 0;
	if (value == 2) {
		return true;
	} else if (value == 1) {
		return !isBoss;
	}
	return false;
}

QuickLootFilter_t Player::getQuickLootFilter() const {
	return quickLootFilter;
}

std::vector<std::shared_ptr<Item>> Player::getInventoryItemsFromId(uint16_t itemId, bool ignore /*= true*/) const {
	std::vector<std::shared_ptr<Item>> itemVector;
	for (int i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		if (!ignore && item->getID() == itemId) {
			itemVector.emplace_back(item);
		}

		if (const auto &container = item->getContainer()) {
			for (ContainerIterator it = container->iterator(); it.hasNext(); it.advance()) {
				const auto &containerItem = *it;
				if (containerItem->getID() == itemId) {
					itemVector.emplace_back(containerItem);
				}
			}
		}
	}

	return itemVector;
}

std::array<double_t, COMBAT_COUNT> Player::getFinalDamageReduction() const {
	std::array<double_t, COMBAT_COUNT> combatReductionArray {};
	combatReductionArray.fill(0);
	calculateDamageReductionFromEquipedItems(combatReductionArray);
	for (int combatTypeIndex = 0; combatTypeIndex < COMBAT_COUNT; combatTypeIndex++) {
		combatReductionArray[combatTypeIndex] = std::clamp<double_t>(
			std::floor(combatReductionArray[combatTypeIndex]),
			-100.,
			100.
		);
	}
	return combatReductionArray;
}

void Player::calculateDamageReductionFromEquipedItems(std::array<double_t, COMBAT_COUNT> &combatReductionArray) const {
	for (uint8_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_LAST; ++slot) {
		const auto &item = inventory[slot];
		if (item) {
			calculateDamageReductionFromItem(combatReductionArray, item);
		}
	}
}

void Player::calculateDamageReductionFromItem(std::array<double_t, COMBAT_COUNT> &combatReductionArray, const std::shared_ptr<Item> &item) const {
	for (uint16_t combatTypeIndex = 0; combatTypeIndex < COMBAT_COUNT; combatTypeIndex++) {
		updateDamageReductionFromItemImbuement(combatReductionArray, item, combatTypeIndex);
		updateDamageReductionFromItemAbility(combatReductionArray, item, combatTypeIndex);
	}
}

void Player::updateDamageReductionFromItemImbuement(
	std::array<double_t, COMBAT_COUNT> &combatReductionArray, const std::shared_ptr<Item> &item, uint16_t combatTypeIndex
) const {
	for (uint8_t imbueSlotId = 0; imbueSlotId < item->getImbuementSlot(); imbueSlotId++) {
		ImbuementInfo imbuementInfo;
		if (item->getImbuementInfo(imbueSlotId, &imbuementInfo) && imbuementInfo.imbuement) {
			const int16_t imbuementAbsorption = imbuementInfo.imbuement->absorbPercent[combatTypeIndex];
			if (imbuementAbsorption != 0) {
				combatReductionArray[combatTypeIndex] = calculateDamageReduction(combatReductionArray[combatTypeIndex], imbuementAbsorption);
			}
		}
	}
}

void Player::updateDamageReductionFromItemAbility(
	std::array<double_t, COMBAT_COUNT> &combatReductionArray, const std::shared_ptr<Item> &item, uint16_t combatTypeIndex
) const {
	if (!item) {
		return;
	}

	const ItemType &itemType = Item::items[item->getID()];
	if (itemType.abilities) {
		const int16_t elementReduction = itemType.abilities->absorbPercent[combatTypeIndex];
		if (elementReduction != 0) {
			combatReductionArray[combatTypeIndex] = calculateDamageReduction(combatReductionArray[combatTypeIndex], elementReduction);
		}
	}
}

double_t Player::calculateDamageReduction(double_t currentTotal, int16_t resistance) const {
	return (100 - currentTotal) / 100.0 * resistance + currentTotal;
}

ItemsTierCountList Player::getStoreInboxItemsId() const {
	ItemsTierCountList inventoryCache;

	const auto &container = getStoreInbox();
	if (container) {
		const auto &items = container->getItems(true);
		for (const auto &containerItem : items) {
			if (!containerItem) {
				continue;
			}

			inventoryCache[{ containerItem->getID(), containerItem->getTier() }] += containerItem->getItemAmount();
		}
	}

	return inventoryCache;
}

ItemsTierCountList Player::getDepotChestItemsId() const {
	ItemsTierCountList inventoryCache;

	for (const auto &[index, depot] : depotChests) {
		const auto &container = depot->getContainer();
		if (!container) {
			continue;
		}

		const auto &items = container->getItems(true);
		for (const auto &containerItem : items) {
			if (!containerItem) {
				continue;
			}

			inventoryCache[{ containerItem->getID(), containerItem->getTier() }] += containerItem->getItemAmount();
		}
	}

	return inventoryCache;
}

ItemsTierCountList Player::getDepotInboxItemsId() const {
	ItemsTierCountList inventoryCache;

	const auto &container = getInbox();
	if (container) {
		const auto &items = container->getItems(true);
		for (const auto &containerItem : items) {
			if (!containerItem) {
				continue;
			}

			inventoryCache[{ containerItem->getID(), containerItem->getTier() }] += containerItem->getItemAmount();
		}
	}

	return inventoryCache;
}

std::vector<std::shared_ptr<Item>> Player::getAllInventoryItems(bool ignoreEquiped /*= false*/, bool ignoreItemWithTier /* false*/) const {
	std::vector<std::shared_ptr<Item>> itemVector;
	for (int i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		// Only get equiped items if ignored equipped is false
		if (!ignoreEquiped) {
			itemVector.emplace_back(item);
		}
		if (const auto &container = item->getContainer()) {
			for (ContainerIterator it = container->iterator(); it.hasNext(); it.advance()) {
				const auto &containedItem = *it;
				if (!containedItem) {
					continue;
				}

				if (ignoreItemWithTier && containedItem->getTier() > 0) {
					continue;
				}

				itemVector.emplace_back(containedItem);
			}
		}
	}

	return itemVector;
}

std::vector<std::shared_ptr<Item>> Player::getEquippedAugmentItemsByType(Augment_t augmentType) const {
	std::vector<std::shared_ptr<Item>> equippedAugmentItemsByType;
	auto equippedAugmentItems = getEquippedItems();

	for (const auto &item : equippedAugmentItems) {
		for (const auto &augment : item->getAugments()) {
			if (augment->type == augmentType) {
				equippedAugmentItemsByType.emplace_back(item);
			}
		}
	}

	return equippedAugmentItemsByType;
}

std::vector<std::shared_ptr<Item>> Player::getEquippedAugmentItems() const {
	std::vector<std::shared_ptr<Item>> equippedAugmentItems;
	auto equippedItems = getEquippedItems();

	for (const auto &item : equippedItems) {
		if (item->getAugments().empty()) {
			continue;
		}
		equippedAugmentItems.emplace_back(item);
	}

	return equippedAugmentItems;
}

std::unordered_map<std::pair<uint16_t, uint8_t>, double, PairHash, PairEqual> Player::getEquippedAugments() const {
	std::unordered_map<std::pair<uint16_t, uint8_t>, double, PairHash, PairEqual> equippedAugments;

	const auto &equippedAugmentItems = getEquippedAugmentItems();
	for (const auto &item : equippedAugmentItems) {
		for (const auto &augment : item->getAugments()) {
			if (augment->type == Augment_t::None) {
				continue;
			}

			const auto &spell = g_spells().getInstantSpellByName(augment->spellName);
			const auto spellId = spell ? spell->getSpellId() : 0;

			if (spellId == 0) {
				continue;
			}

			const auto key = std::make_pair(spellId, static_cast<uint8_t>(augment->type));

			double divisor = augment->type == Augment_t::Cooldown ? -1000.0 : 100.0;

			equippedAugments[key] += augment->value / divisor;
		}
	}

	return equippedAugments;
}

std::vector<std::shared_ptr<Item>> Player::getEquippedItems() const {
	static const std::vector valid_slots {
		CONST_SLOT_HEAD,
		CONST_SLOT_NECKLACE,
		CONST_SLOT_BACKPACK,
		CONST_SLOT_ARMOR,
		CONST_SLOT_RIGHT,
		CONST_SLOT_LEFT,
		CONST_SLOT_LEGS,
		CONST_SLOT_FEET,
		CONST_SLOT_RING,
	};

	std::vector<std::shared_ptr<Item>> valid_items;
	for (const auto &slot : valid_slots) {
		const auto &item = inventory[slot];
		if (!item) {
			continue;
		}

		valid_items.emplace_back(item);
	}

	return valid_items;
}

std::map<uint32_t, uint32_t> &Player::getAllItemTypeCount(std::map<uint32_t, uint32_t> &countMap) const {
	for (const auto &item : getAllInventoryItems()) {
		countMap[static_cast<uint32_t>(item->getID())] += Item::countByType(item, -1);
	}
	return countMap;
}

std::map<uint16_t, uint16_t> &Player::getAllSaleItemIdAndCount(std::map<uint16_t, uint16_t> &countMap) const {
	for (const auto &item : getAllInventoryItems(false, true)) {
		if (item->getID() != ITEM_GOLD_POUCH) {
			if (!item->hasMarketAttributes()) {
				continue;
			}

			if (const auto &container = item->getContainer()) {
				if (!container->empty()) {
					continue;
				}
			}
		}

		countMap[item->getID()] += item->getItemCount();
	}

	return countMap;
}

void Player::getAllItemTypeCountAndSubtype(std::map<uint32_t, uint32_t> &countMap) const {
	for (const auto &item : getAllInventoryItems()) {
		const uint16_t itemId = item->getID();
		if (Item::items[itemId].isFluidContainer()) {
			countMap[static_cast<uint32_t>(itemId) | (item->getAttribute<uint32_t>(ItemAttribute_t::FLUIDTYPE)) << 16] += item->getItemCount();
		} else {
			countMap[static_cast<uint32_t>(itemId)] += item->getItemCount();
		}
	}
}

std::shared_ptr<Item> Player::getForgeItemFromId(uint16_t itemId, uint8_t tier, const std::shared_ptr<Item> &exclude /*= nullptr*/) const {
	for (const auto &item : getAllInventoryItems(true)) {
		if (!item || item == exclude) {
			continue;
		}
		if (item->hasImbuements()) {
			continue;
		}

		if (item->getID() == itemId && item->getTier() == tier) {
			return item;
		}
	}

	return nullptr;
}

std::shared_ptr<Thing> Player::getThing(size_t index) const {
	if (index >= CONST_SLOT_FIRST && index <= CONST_SLOT_LAST) {
		return inventory[index];
	}
	return nullptr;
}

bool Player::updateSaleShopList(const std::shared_ptr<Item> &item) {
	if (!item) {
		return true;
	}
	const uint16_t itemId = item->getID();
	if (!itemId) {
		return true;
	}

	g_dispatcher().addEvent([creatureId = getID()] { g_game().updatePlayerSaleItems(creatureId); }, __FUNCTION__);
	scheduledSaleUpdate = true;
	return true;
}

void Player::updateSaleShopList() {
	g_dispatcher().addEvent([creatureId = getID()] { g_game().updatePlayerSaleItems(creatureId); }, __FUNCTION__);
	scheduledSaleUpdate = true;
}

void Player::updateState() {
	updateInventoryWeight();
	updateItemsLight();
	sendInventoryIds();
	sendStats();
	if (shopOwner) {
		updateSaleShopList();
	}
}

bool Player::hasShopItemForSale(uint16_t itemId, uint8_t subType) const {
	if (!shopOwner) {
		return false;
	}

	const ItemType &itemType = Item::items[itemId];
	const auto &shoplist = shopOwner->getShopItemVector(getGUID());
	return std::ranges::any_of(shoplist, [&](const ShopBlock &shopBlock) {
		return shopBlock.itemId == itemId && shopBlock.itemBuyPrice != 0 && (!itemType.isFluidContainer() || shopBlock.itemSubType == subType);
	});
}

void Player::internalAddThing(const std::shared_ptr<Thing> &thing) {
	internalAddThing(0, thing);
}

void Player::internalAddThing(uint32_t index, const std::shared_ptr<Thing> &thing) {
	if (!thing) {
		return;
	}

	const auto &item = thing->getItem();
	if (!item) {
		return;
	}

	// index == 0 means we should equip this item at the most appropiate slot (no action required here)
	if (index >= CONST_SLOT_FIRST && index <= CONST_SLOT_LAST) {
		if (inventory[index]) {
			return;
		}

		inventory[index] = item;
		item->setParent(static_self_cast<Player>());
	}
}

// safe-trade functions

void Player::setTradeState(TradeState_t state) {
	tradeState = state;
}

TradeState_t Player::getTradeState() const {
	return tradeState;
}

std::shared_ptr<Item> Player::getTradeItem() {
	return tradeItem;
}

// shop functions

void Player::setShopOwner(std::shared_ptr<Npc> owner) {
	shopOwner = std::move(owner);
}

std::shared_ptr<Npc> Player::getShopOwner() const {
	return shopOwner;
}

bool Player::setFollowCreature(const std::shared_ptr<Creature> &creature) {
	if (!Creature::setFollowCreature(creature)) {
		setFollowCreature(nullptr);
		setAttackedCreature(nullptr);

		sendCancelMessage(RETURNVALUE_THEREISNOWAY);
		sendCancelTarget();
		stopWalk();
		return false;
	}
	return true;
}

bool Player::setAttackedCreature(const std::shared_ptr<Creature> &creature) {
	if (!Creature::setAttackedCreature(creature)) {
		sendCancelTarget();
		return false;
	}

	const auto &followCreature = getFollowCreature();
	if (chaseMode && creature) {
		if (followCreature != creature) {
			setFollowCreature(creature);
		}
	} else if (followCreature) {
		setFollowCreature(nullptr);
	}

	if (creature) {
		checkCreatureAttack();
	}
	return true;
}

void Player::goToFollowCreature() {
	if (!walkTask) {
		if ((OTSYS_TIME() - lastFailedFollow) < 2000) {
			return;
		}

		Creature::goToFollowCreature();

		if (getFollowCreature() && !hasFollowPath) {
			lastFailedFollow = OTSYS_TIME();
		}
	}
}

void Player::getPathSearchParams(const std::shared_ptr<Creature> &creature, FindPathParams &fpp) {
	Creature::getPathSearchParams(creature, fpp);
	fpp.fullPathSearch = true;
}

uint64_t Player::getGainedExperience(const std::shared_ptr<Creature> &attacker) const {
	if (g_configManager().getBoolean(EXPERIENCE_FROM_PLAYERS)) {
		const auto &attackerPlayer = attacker->getPlayer();
		if (attackerPlayer && attackerPlayer.get() != this && skillLoss && std::abs(static_cast<int32_t>(attackerPlayer->getLevel() - level)) <= g_configManager().getNumber(EXP_FROM_PLAYERS_LEVEL_RANGE)) {
			return std::max<uint64_t>(0, std::floor(getLostExperience() * getDamageRatio(attacker) * 0.75));
		}
	}
	return 0;
}

void Player::onFollowCreature(const std::shared_ptr<Creature> &creature) {
	if (!creature) {
		stopWalk();
	}
}

void Player::setChaseMode(bool mode) {
	const bool prevChaseMode = chaseMode;
	chaseMode = mode;
	const auto &attackedCreature = getAttackedCreature();
	const auto &followCreature = getFollowCreature();

	if (prevChaseMode != chaseMode) {
		if (chaseMode) {
			if (!followCreature && attackedCreature) {
				// chase opponent
				setFollowCreature(attackedCreature);
			}
		} else if (attackedCreature) {
			setFollowCreature(nullptr);
			cancelNextWalk = true;
		}
	}
}

void Player::setFightMode(FightMode_t mode) {
	fightMode = mode;

	sendStats();
	sendSkills();
}

void Player::setSecureMode(bool mode) {
	secureMode = mode;
}

void Player::setPvpMode(PvpMode_t mode) {
	if (ExpertPvp::isEnabled() && mode == PVP_MODE_RED_FIST && getSkull() == SKULL_BLACK) {
		return;
	}
	(void)m_pvpPlayer.setMode(mode);
}

PvpMode_t Player::getPvpMode() const {
	const auto mode = m_pvpPlayer.getMode();
	return mode == PVP_MODE_RED_FIST && getSkull() == SKULL_BLACK && ExpertPvp::isEnabled() ? PVP_MODE_DOVE : mode;
}

Faction_t Player::getFaction() const {
	return faction;
}

void Player::setFaction(Faction_t factionId) {
	faction = factionId;
}

void Player::onWalkAborted() {
	setNextWalkActionTask(nullptr);
	sendCancelWalk();
}

void Player::onWalkComplete() {
	if (hasCondition(CONDITION_FEARED)) {
		/**
		 * The walk is only processed during the fear condition execution,
		 * but adding this check and executing the condition here as soon it ends
		 * makes the fleeing more smooth and with litle to no hickups.
		 */

		g_logger().debug("[Player::onWalkComplete] Executing feared conditions as players completed it's walk.");
		const auto &fearedCondition = getCondition(CONDITION_FEARED);
		if (fearedCondition) {
			fearedCondition->executeCondition(static_self_cast<Player>(), 0);
		}
	}

	if (walkTask) {
		walkTask->setLane(DispatcherLane::PlayerAction);
		walkTask->setProducerToken(getID());
		walkTaskEvent = g_dispatcher().scheduleEvent(walkTask);
		if (walkTaskEvent == 0) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		}
		walkTask = nullptr;
	}
}

void Player::stopWalk() {
	cancelNextWalk = true;
}

LightInfo Player::getCreatureLight() const {
	if (internalLight.level > itemsLight.level) {
		return internalLight;
	}
	return itemsLight;
}

void Player::updateItemsLight(bool internal /*=false*/) {
	LightInfo maxLight;

	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; ++i) {
		const auto &item = inventory[i];
		if (item) {
			const auto &curLight = item->getLightInfo();

			if (curLight.level > maxLight.level) {
				maxLight = curLight;
			}
		}
	}

	if (itemsLight.level != maxLight.level || itemsLight.color != maxLight.color) {
		itemsLight = maxLight;

		if (!internal) {
			g_game().changeLight(static_self_cast<Player>());
		}
	}
}

void Player::onAddCondition(ConditionType_t type) {
	Creature::onAddCondition(type);

	if (type == CONDITION_PARALYZE) {
		updateParalyzeWalkExhaust();
	}

	if (type == CONDITION_OUTFIT && isMounted()) {
		dismount();
		wasMounted = true;
	}

	sendIcons();
}

void Player::onCleanseCondition(ConditionType_t type) const {
	static const std::unordered_map<ConditionType_t, std::string_view> conditionMessages = {
		{ CONDITION_POISON, "poisoned" },
		{ CONDITION_FIRE, "burning" },
		{ CONDITION_ENERGY, "electrified" },
		{ CONDITION_FREEZING, "freezing" },
		{ CONDITION_CURSED, "cursed" },
		{ CONDITION_DAZZLED, "dazzled" },
		{ CONDITION_BLEEDING, "bleeding" },
		{ CONDITION_PARALYZE, "paralyzed" },
		{ CONDITION_ROOTED, "rooted" },
		{ CONDITION_FEARED, "feared" },
		{ CONDITION_LESSERHEX, "hexed" },
		{ CONDITION_INTENSEHEX, "hexed" },
		{ CONDITION_GREATERHEX, "hexed" }
	};

	auto it = conditionMessages.find(type);
	if (it != conditionMessages.end()) {
		sendTextMessage(MESSAGE_PARTY, fmt::format("You are no longer {}. (cleanse charm)", it->second));
	}
}

void Player::onAddCombatCondition(ConditionType_t type) {
	if (type == CONDITION_PARALYZE) {
		updateParalyzeWalkExhaust();
	}

	if (IsConditionSuppressible(type)) {
		updateLastConditionTime(type);
	}
	switch (type) {
		case CONDITION_POISON:
			sendTextMessage(MESSAGE_FAILURE, "You are poisoned.");
			break;

		case CONDITION_DROWN:
			sendTextMessage(MESSAGE_FAILURE, "You are drowning.");
			break;

		case CONDITION_PARALYZE:
			sendTextMessage(MESSAGE_FAILURE, "You are paralyzed.");
			break;

		case CONDITION_DRUNK:
			sendTextMessage(MESSAGE_FAILURE, "You are drunk.");
			break;

		case CONDITION_LESSERHEX:

		case CONDITION_INTENSEHEX:

		case CONDITION_GREATERHEX:

			sendTextMessage(MESSAGE_FAILURE, "You are hexed.");
			break;
		case CONDITION_ROOTED:
			sendTextMessage(MESSAGE_FAILURE, "You are rooted.");
			break;

		case CONDITION_FEARED:
			sendTextMessage(MESSAGE_FAILURE, "You are feared.");
			break;

		case CONDITION_CURSED:
			sendTextMessage(MESSAGE_FAILURE, "You are cursed.");
			break;

		case CONDITION_FREEZING:
			sendTextMessage(MESSAGE_FAILURE, "You are freezing.");
			break;

		case CONDITION_DAZZLED:
			sendTextMessage(MESSAGE_FAILURE, "You are dazzled.");
			break;

		case CONDITION_BLEEDING:
			sendTextMessage(MESSAGE_FAILURE, "You are bleeding.");
			break;

		case CONDITION_AGONY:
			sendTextMessage(MESSAGE_FAILURE, "You are in agony.");
			break;

		default:
			break;
	}
}

void Player::onEndCondition(ConditionType_t type) {
	Creature::onEndCondition(type);

	const auto &conditionFight = getCondition(CONDITION_INFIGHT);
	if (type == CONDITION_INFIGHT && !conditionFight) {
		onIdleStatus();
		const bool hasPzLockOnly = pzLockOnlyUntil > OTSYS_TIME();
		if (hasPzLockOnly) {
			pzLocked = true;
		} else {
			pzLockOnlyUntil = 0;
			pzLocked = false;
		}
		clearAttacked();
		sendOpenPvpSituations();

		if (!hasPzLockOnly && getSkull() != SKULL_RED && getSkull() != SKULL_BLACK) {
			setSkull(SKULL_NONE);
		}
	}

	if (type == CONDITION_OUTFIT && wasMounted) {
		toggleMount(true);
	}

	sendIcons();
}

void Player::onCombatRemoveCondition(const std::shared_ptr<Condition> &condition) {
	if (!condition) {
		return;
	}

	// Creature::onCombatRemoveCondition(condition);
	if (condition->getId() > 0) {
		// Means the condition is from an item, id == slot
		if (g_game().getWorldType() == WORLD_TYPE_PVP_ENFORCED) {
			const auto &item = getInventoryItem(static_cast<Slots_t>(condition->getId()));
			if (item) {
				// 25% chance to destroy the item
				if (25 >= uniform_random(1, 100)) {
					g_game().internalRemoveItem(item);
				}
			}
		}
	} else {
		if (!canDoAction()) {
			const uint32_t delay = getNextActionTime();
			const int32_t ticks = delay - (delay % EVENT_CREATURE_THINK_INTERVAL);
			if (ticks < 0 || condition->getType() == CONDITION_PARALYZE) {
				removeCondition(condition);
			} else {
				condition->setTicks(ticks);
			}
		} else {
			removeCondition(condition);
		}
	}
}

void Player::onAttackedCreature(const std::shared_ptr<Creature> &target) {
	Creature::onAttackedCreature(target);

	if (!target) {
		return;
	}

	if (target->getZoneType() == ZONE_PVP) {
		return;
	}

	if (target == getPlayer()) {
		addInFightTicks();
		return;
	}

	if (hasFlag(PlayerFlags_t::NotGainInFight)) {
		return;
	}

	const auto &targetPlayer = target->getPlayer();
	if (targetPlayer && !ExpertPvp::isEnabled() && !isPartner(targetPlayer) && !isGuildMate(targetPlayer)) {
		if (!pzLocked && g_game().getWorldType() == WORLD_TYPE_PVP_ENFORCED) {
			pzLocked = true;
			sendIcons();
		}

		if (getSkull() == SKULL_NONE && getSkullClient(targetPlayer) == SKULL_YELLOW) {
			addAttacked(targetPlayer);
			targetPlayer->sendCreatureSkull(static_self_cast<Player>());
		} else if (!targetPlayer->hasAttacked(static_self_cast<Player>())) {
			if (!pzLocked) {
				pzLocked = true;
				sendIcons();
			}

			if (!Combat::isInPvpZone(static_self_cast<Player>(), targetPlayer) && !isInWar(targetPlayer)) {
				addAttacked(targetPlayer);

				if (targetPlayer->getSkull() == SKULL_NONE && getSkull() == SKULL_NONE && !targetPlayer->hasKilled(static_self_cast<Player>())) {
					setSkull(SKULL_WHITE);
				}

				if (getSkull() == SKULL_NONE) {
					targetPlayer->sendCreatureSkull(static_self_cast<Player>());
				}
			}
		}
	}

	addInFightTicks();
	sendOpenPvpSituations();
}

void Player::onAttacked() {
	Creature::onAttacked();

	addInFightTicks();
	sendOpenPvpSituations();
}

void Player::onIdleStatus() {
	Creature::onIdleStatus();

	if (m_party) {
		m_party->clearPlayerPoints(static_self_cast<Player>());
	}
}

void Player::onPlacedCreature() {
	// scripting event - onLogin
	if (!g_creatureEvents().playerLogin(static_self_cast<Player>())) {
		removePlayer(true);
	}

	this->onChangeZone(this->getZoneType());

	refreshSkullTicksFromLastKill();
	sendUnjustifiedPoints();
	sendOpenPvpSituations();

	const auto activeEvents = g_eventsScheduler().getActiveEvents();
	if (!activeEvents.empty()) {
		std::string eventsList;
		for (size_t i = 0; i < activeEvents.size(); ++i) {
			eventsList.append(activeEvents[i]);
			if (i < activeEvents.size() - 1) {
				eventsList.append(", ");
			}
		}
		g_logger().info("[{}] Active EventScheduler: {}", getName(), eventsList);
		sendTextMessage(MESSAGE_BOOSTED_CREATURE, fmt::format("Active EventScheduler: {}", eventsList));
	}
}

void Player::onAttackedCreatureDrainHealth(const std::shared_ptr<Creature> &target, int32_t points) {
	Creature::onAttackedCreatureDrainHealth(target, points);

	if (target) {
		if (m_party && !Combat::isPlayerCombat(target)) {
			const auto &tmpMonster = target->getMonster();
			if (tmpMonster && tmpMonster->isHostile()) {
				// We have fulfilled a requirement for shared experience
				m_party->updatePlayerTicks(static_self_cast<Player>(), points);
			}
		}
	}
}

void Player::onTargetCreatureGainHealth(const std::shared_ptr<Creature> &target, int32_t points) {
	if (target && m_party) {
		std::shared_ptr<Player> tmpPlayer = nullptr;

		if (isPartner(tmpPlayer) && (tmpPlayer != getPlayer())) {
			tmpPlayer = target->getPlayer();
		} else if (const auto &targetMaster = target->getMaster()) {
			if (const auto &targetMasterPlayer = targetMaster->getPlayer()) {
				tmpPlayer = targetMasterPlayer;
			}
		}

		if (isPartner(tmpPlayer)) {
			m_party->updatePlayerTicks(static_self_cast<Player>(), points);
		}
	}
}

void Player::noteExpertAggressor(uint32_t attackerGuid) {
	const auto now = OTSYS_TIME();
	std::erase_if(expertAggressors, [now](const auto &entry) { return entry.second < now; });
	expertAggressors[attackerGuid] = now + g_configManager().getNumber(PZ_LOCKED);
}

void Player::collectExpertAggressors(std::unordered_set<std::shared_ptr<Player>> &participants) {
	// Contact alone must not turn a monster kill into a PvP death.
	if (participants.empty()) {
		expertAggressors.clear();
		return;
	}
	const auto now = OTSYS_TIME();
	for (const auto &[id, expiry] : expertAggressors) {
		if (expiry >= now) {
			if (const auto attacker = g_game().getPlayerByGUID(id)) {
				participants.insert(attacker);
			}
		}
	}
	expertAggressors.clear();
}

bool Player::onKilledPlayer(const std::shared_ptr<Player> &target, bool lastHit) {
	return onKilledPlayerFrag(target, lastHit, false, 1.0);
}

bool Player::onKilledPlayerFrag(const std::shared_ptr<Player> &target, bool lastHit, bool participant, double weight) {
	bool unjustified = false;
	if (target->getZoneType() == ZONE_PVP) {
		target->setDropLoot(false);
		target->setSkillLoss(false);
	} else if (!hasFlag(PlayerFlags_t::NotGainInFight) && !isPartner(target)) {
		if (!Combat::isInPvpZone(getPlayer(), target) && (participant || hasAttacked(target)) && !target->hasAttacked(getPlayer()) && !isGuildMate(target) && target != getPlayer()) {
			if (target->hasKilled(getPlayer())) {
				for (auto &kill : target->unjustifiedKills) {
					if (kill.target == getGUID() && kill.unavenged) {
						kill.unavenged = false;
						removeAttacked(target);
						break;
					}
				}
			} else if (target->getSkull() == SKULL_NONE && !isInWar(target)) {
				unjustified = true;
				addUnjustifiedDead(target, weight);
			}

			if (lastHit && hasCondition(CONDITION_INFIGHT) && (!participant || !isInWar(target))) {
				pzLocked = true;
				const auto &condition = Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_INFIGHT, g_configManager().getNumber(WHITE_SKULL_TIME), 0);
				addCondition(condition);
			}
		}
	}
	return unjustified;
}

void Player::addHuntingTaskKill(const std::shared_ptr<MonsterType> &mType) {
	const auto &taskSlot = getTaskHuntingWithCreature(mType->info.raceid);
	if (!taskSlot) {
		return;
	}

	if (const auto &option = g_ioprey().getTaskRewardOption(taskSlot)) {
		taskSlot->currentKills += 1;
		if ((taskSlot->upgrade && taskSlot->currentKills >= option->secondKills) || (!taskSlot->upgrade && taskSlot->currentKills >= option->firstKills)) {
			taskSlot->state = PreyTaskDataState_Completed;
			const std::string message = "You succesfully finished your hunting task. Your reward is ready to be claimed!";
			sendTextMessage(MESSAGE_STATUS, message);
		}
		reloadTaskSlot(taskSlot->id);
	}
}

void Player::addBestiaryKill(const std::shared_ptr<MonsterType> &mType) {
	if (mType->isBoss()) {
		return;
	}
	uint32_t kills = g_configManager().getNumber(BESTIARY_KILL_MULTIPLIER);

	auto scopedDoubleBestiary = g_kv().scoped("eventscheduler")->get("double-bestiary");
	bool doubleBestiaryEnabled = scopedDoubleBestiary && scopedDoubleBestiary->get<bool>();
	if (doubleBestiaryEnabled) {
		kills *= 2;
		g_logger().debug("[{}] double bestiary is enabled.", __FUNCTION__);
	}

	if (isConcoctionActive(Concoction_t::BestiaryBetterment)) {
		kills *= 2;
	}
	g_iobestiary().addBestiaryKill(getPlayer(), mType, kills);
}

void Player::addBosstiaryKill(const std::shared_ptr<MonsterType> &mType) {
	if (!mType->isBoss()) {
		return;
	}
	uint32_t kills = g_configManager().getNumber(BOSSTIARY_KILL_MULTIPLIER);

	auto scopedDoubleBosstiary = g_kv().scoped("eventscheduler")->get("double-bosstiary");
	bool doubleBosstiaryEnabled = scopedDoubleBosstiary && scopedDoubleBosstiary->get<bool>();
	if (doubleBosstiaryEnabled) {
		kills *= 2;
		g_logger().debug("[{}] double bosstiary is enabled.", __FUNCTION__);
	}

	if (g_ioBosstiary().getBoostedBossId() == mType->info.raceid) {
		kills *= g_configManager().getNumber(BOOSTED_BOSS_KILL_BONUS);
	}
	g_ioBosstiary().addBosstiaryKill(getPlayer(), mType, kills);
}

bool Player::onKilledMonster(const std::shared_ptr<Monster> &monster) {
	if (hasFlag(PlayerFlags_t::NotGenerateLoot)) {
		monster->setDropLoot(false);
	}
	if (monster->hasBeenSummoned()) {
		return false;
	}
	const auto &mType = monster->getMonsterType();
	if (mType == nullptr) {
		g_logger().error("[{}] Monster type is null.", __FUNCTION__);
		return false;
	}
	if (!monster->getSoulPit()) {
		g_callbacks().executeCallback(EventCallback_t::playerOnKill, getPlayer(), monster);
		addHuntingTaskKill(mType);
		addBestiaryKill(mType);
		addBosstiaryKill(mType);
	}
	return false;
}

void Player::gainExperience(uint64_t gainExp, const std::shared_ptr<Creature> &target) {
	if (hasFlag(PlayerFlags_t::NotGainExperience) || gainExp == 0 || staminaMinutes == 0) {
		return;
	}

	addExperience(target, gainExp, true);
}

void Player::onGainExperience(uint64_t gainExp, const std::shared_ptr<Creature> &target) {
	if (hasFlag(PlayerFlags_t::NotGainExperience)) {
		return;
	}

	if (target && !target->getPlayer() && m_party && m_party->isSharedExperienceActive() && m_party->isSharedExperienceEnabled()) {
		m_party->shareExperience(gainExp, target);
		// We will get a share of the experience through the sharing mechanism
		return;
	}

	Creature::onGainExperience(gainExp, target);
	gainExperience(gainExp, target);
}

void Player::onGainSharedExperience(uint64_t gainExp, const std::shared_ptr<Creature> &target) {
	gainExperience(gainExp, target);
}

bool Player::isImmune(CombatType_t type) const {
	if (hasFlag(PlayerFlags_t::CannotBeAttacked)) {
		return true;
	}
	return Creature::isImmune(type);
}

bool Player::isImmune(ConditionType_t type) const {
	if (hasFlag(PlayerFlags_t::CannotBeAttacked)) {
		return true;
	}

	return m_conditionImmunities[static_cast<size_t>(type)];
}

bool Player::isAttackable() const {
	return !hasFlag(PlayerFlags_t::CannotBeAttacked);
}

bool Player::lastHitIsPlayer(const std::shared_ptr<Creature> &lastHitCreature) {
	if (!lastHitCreature) {
		return false;
	}

	if (lastHitCreature->getPlayer()) {
		return true;
	}

	const auto &lastHitMaster = lastHitCreature->getMaster();
	return lastHitMaster && lastHitMaster->getPlayer();
}

void Player::changeHealth(int32_t healthChange, bool sendHealthChange /* = true*/) {
	Creature::changeHealth(healthChange, sendHealthChange);
	sendStats();
}

void Player::changeMana(int32_t manaChange) {
	if (!hasFlag(PlayerFlags_t::HasInfiniteMana)) {
		Creature::changeMana(manaChange);
	}
	g_game().addPlayerMana(static_self_cast<Player>());
	sendStats();
}

void Player::changeSoul(int32_t soulChange) {
	if (soulChange > 0) {
		soul += std::min<int32_t>(soulChange * g_configManager().getFloat(RATE_SOUL_REGEN), vocation->getSoulMax() - soul);
	} else {
		soul = std::max<int32_t>(0, soul + soulChange);
	}

	sendStats();
}

bool Player::canWear(uint16_t lookType, uint8_t addons) const {
	if (g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS) && lookType != 0 && !g_game().isLookTypeRegistered(lookType)) {
		g_logger().warn("[Player::canWear] An unregistered creature looktype type with id '{}' was blocked to prevent client crash.", lookType);
		return false;
	}

	if (group && group->access) {
		return true;
	}

	const auto &outfit = Outfits::getInstance().getOutfitByLookType(getPlayer(), lookType);
	if (!outfit) {
		return false;
	}

	if (outfit->premium && !isPremium()) {
		return false;
	}

	if (outfit->unlocked && addons == 0) {
		return true;
	}

	for (const auto &outfitEntry : outfits) {
		if (outfitEntry.lookType != lookType) {
			continue;
		}
		return (outfitEntry.addons & addons) == addons;
	}
	return false;
}

void Player::setSpecialMenuAvailable(bool stashBool, bool marketMenuBool, bool depotSearchBool) {
	// Closing depot search when player have special container disabled and it's still open.
	if (isDepotSearchOpen() && !depotSearchBool && depotSearch) {
		depotSearchOnItem = { 0, 0 };
		sendCloseDepotSearch();
	}

	// Menu option 'stow, stow container ...'
	// Menu option 'show in market'
	// Menu option to open depot search
	m_isStashMenuAvailable = stashBool;
	marketMenu = marketMenuBool;
	depotSearch = depotSearchBool;
	if (client) {
		client->sendSpecialContainersAvailable();
	}
}

bool Player::hasOwnedOutfit(uint16_t lookType, uint8_t addons) const {
	return std::ranges::any_of(outfits, [lookType, addons](const auto &entry) {
		return entry.lookType == lookType && (entry.addons & addons) == addons;
	});
}

void Player::addOutfit(uint16_t lookType, uint8_t addons) {
	for (auto &outfitEntry : outfits) {
		if (outfitEntry.lookType == lookType) {
			outfitEntry.addons |= addons;
			return;
		}
	}
	outfits.emplace_back(lookType, addons);
}

bool Player::removeOutfit(uint16_t lookType) {
	for (auto it = outfits.begin(), end = outfits.end(); it != end; ++it) {
		const auto &entry = *it;
		if (entry.lookType == lookType) {
			outfits.erase(it);
			return true;
		}
	}
	return false;
}

bool Player::removeOutfitAddon(uint16_t lookType, uint8_t addons) {
	for (OutfitEntry &outfitEntry : outfits) {
		if (outfitEntry.lookType == lookType) {
			outfitEntry.addons &= ~addons;
			return true;
		}
	}
	return false;
}

bool Player::getOutfitAddons(const std::shared_ptr<Outfit> &outfit, uint8_t &addons) const {
	if (group->access) {
		addons = 3;
		return true;
	}

	if (outfit->premium && !isPremium()) {
		return false;
	}

	for (const OutfitEntry &outfitEntry : outfits) {
		if (outfitEntry.lookType != outfit->lookType) {
			continue;
		}

		addons = outfitEntry.addons;
		return true;
	}

	if (!outfit->unlocked) {
		return false;
	}

	addons = 0;
	return true;
}

bool Player::canFamiliar(uint16_t lookType) const {
	if (group->access) {
		return true;
	}

	const auto &familiar = Familiars::getInstance().getFamiliarByLookType(getVocationId(), lookType);
	if (!familiar) {
		return false;
	}

	if (familiar->premium && !isPremium()) {
		return false;
	}

	if (familiar->unlocked) {
		return true;
	}

	if (std::ranges::any_of(familiars, [&](const FamiliarEntry &familiarEntry) {
			return familiarEntry.lookType == lookType;
		})) {
		return true;
	}

	return false;
}

void Player::addFamiliar(uint16_t lookType) {
	if (std::ranges::none_of(familiars, [&](const FamiliarEntry &familiarEntry) {
			return familiarEntry.lookType == lookType;
		})) {
		familiars.emplace_back(lookType);
	}
}

bool Player::removeFamiliar(uint16_t lookType) {
	const auto initialSize = familiars.size();
	std::erase_if(familiars, [lookType](const FamiliarEntry &entry) {
		return entry.lookType == lookType;
	});
	return familiars.size() != initialSize;
}

bool Player::getFamiliar(const std::shared_ptr<Familiar> &familiar) const {
	if (group->access) {
		return true;
	}

	if (familiar->premium && !isPremium()) {
		return false;
	}

	if (std::ranges::any_of(familiars, [&](const FamiliarEntry &familiarEntry) {
			return familiarEntry.lookType == familiar->lookType;
		})) {
		return true;
	}

	if (!familiar->unlocked) {
		return false;
	}

	return true;
}

void Player::setFamiliarLooktype(uint16_t familiarLooktype) {
	this->defaultOutfit.lookFamiliarsType = familiarLooktype;
}

bool Player::canLogout() {
	if (isConnecting) {
		return false;
	}

	const auto &tile = getTile();
	if (!tile) {
		return false;
	}

	if (tile->hasFlag(TILESTATE_NOLOGOUT)) {
		return false;
	}

	if (tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
		return true;
	}

	return !isPzLocked() && !hasCondition(CONDITION_INFIGHT);
}

bool Player::hasKilled(const std::shared_ptr<Player> &player) const {
	return std::ranges::any_of(unjustifiedKills, [&](const auto &kill) {
		return kill.target == player->getGUID() && (getTimeNow() - kill.time) < g_configManager().getNumber(ORANGE_SKULL_DURATION) * 24 * 60 * 60 && kill.unavenged;
	});
}

size_t Player::getMaxDepotItems() const {
	if (group->maxDepotItems != 0) {
		return group->maxDepotItems;
	}
	if (isPremium()) {
		return g_configManager().getNumber(PREMIUM_DEPOT_LIMIT);
	}
	return g_configManager().getNumber(FREE_DEPOT_LIMIT);
}

bool Player::canExiva(const std::string &spellParam) const {
	if (g_game().getWorldType() != WORLD_TYPE_NO_PVP) {
		return true;
	}

	const auto &targetPlayer = g_game().getPlayerByName(spellParam);
	if (!targetPlayer) {
		return false;
	}

	const auto &targetRestrictions = targetPlayer->getExivaRestrictions();

	if (targetRestrictions.allowAll) {
		return true;
	}

	if (targetRestrictions.allowOwnGuild) {
		const auto &sourceGuild = getGuild();
		const auto &targetGuild = targetPlayer->getGuild();
		if (sourceGuild && targetGuild && sourceGuild->getId() == targetGuild->getId()) {
			return true;
		}
	}

	if (targetRestrictions.allowOwnParty) {
		const auto &sourceParty = getParty();
		const auto &targetParty = targetPlayer->getParty();
		if (sourceParty && targetParty && sourceParty == targetParty) {
			return true;
		}
	}

	if (targetRestrictions.allowVipList && targetPlayer->vip().exists(getGUID())) {
		return true;
	}

	if (targetRestrictions.allowGuildWhitelist) {
		const auto &playerGuild = getGuild();
		if (playerGuild) {
			auto it = std::ranges::find(targetRestrictions.guildWhitelist, playerGuild->getId());
			if (it != targetRestrictions.guildWhitelist.end()) {
				return true;
			}
		}
	}

	if (targetRestrictions.allowPlayerWhitelist) {
		auto it = std::ranges::find(targetRestrictions.playerWhitelist, getGUID());
		if (it != targetRestrictions.playerWhitelist.end()) {
			return true;
		}
	}

	return false;
}

// tile
// send methods
// tile
// send methods

void Player::sendAddTileItem(const std::shared_ptr<Tile> &itemTile, const Position &pos, const std::shared_ptr<Item> &item) {
	if (client) {
		int32_t stackpos = itemTile->getStackposOfItem(static_self_cast<Player>(), item);
		if (stackpos != -1) {
			client->sendAddTileItem(pos, stackpos, item);
		}
	}
}

void Player::sendUpdateTileItem(const std::shared_ptr<Tile> &updateTile, const Position &pos, const std::shared_ptr<Item> &item) {
	if (client) {
		int32_t stackpos = updateTile->getStackposOfItem(static_self_cast<Player>(), item);
		if (stackpos != -1) {
			client->sendUpdateTileItem(pos, stackpos, item);
		}
	}
}

void Player::sendRemoveTileThing(const Position &pos, int32_t stackpos) const {
	if (stackpos != -1 && client) {
		client->sendRemoveTileThing(pos, stackpos);
	}
}

void Player::sendUpdateTileCreature(const std::shared_ptr<Creature> &creature) {
	if (client) {
		client->sendUpdateTileCreature(creature->getPosition(), creature->getTile()->getClientIndexOfCreature(static_self_cast<Player>(), creature), creature);
	}
}

std::string Player::getObjectPronoun() const {
	return getPlayerObjectPronoun(pronoun, sex, name);
}

std::string Player::getSubjectPronoun() const {
	return getPlayerSubjectPronoun(pronoun, sex, name);
}

std::string Player::getPossessivePronoun() const {
	return getPlayerPossessivePronoun(pronoun, sex, name);
}

std::string Player::getReflexivePronoun() const {
	return getPlayerReflexivePronoun(pronoun, sex, name);
}

std::string Player::getSubjectVerb(bool past) const {
	return getVerbForPronoun(pronoun, past);
}

void Player::setSex(PlayerSex_t newSex) {
	sex = newSex;
}

void Player::setPronoun(PlayerPronoun_t newPronoun) {
	pronoun = newPronoun;
}

Skulls_t Player::getSkull() const {
	if (hasFlag(PlayerFlags_t::NotGainInFight)) {
		return SKULL_NONE;
	}
	return skull;
}

Skulls_t Player::getSkullClient(const std::shared_ptr<Creature> &creature) {
	if (!creature || g_game().getWorldType() != WORLD_TYPE_PVP) {
		return SKULL_NONE;
	}

	const auto &player = creature->getPlayer();
	if (ExpertPvp::isEnabled() && player && player.get() != this && player->getSkull() == SKULL_WHITE && player->hasKilled(getPlayer())) {
		return SKULL_ORANGE;
	}
	if (player && player->getSkull() == SKULL_NONE) {
		if (player.get() == this) {
			if (std::ranges::any_of(unjustifiedKills, [&](const auto &kill) {
					return kill.unavenged && (getTimeNow() - kill.time) < g_configManager().getNumber(ORANGE_SKULL_DURATION) * 24 * 60 * 60;
				})) {
				return SKULL_ORANGE;
			}
		}

		if (player->hasKilled(getPlayer())) {
			return SKULL_ORANGE;
		}

		if (player->hasAttacked(getPlayer())) {
			return SKULL_YELLOW;
		}

		if (m_party && m_party == player->m_party) {
			return SKULL_GREEN;
		}
	}
	return Creature::getSkullClient(creature);
}

int64_t Player::getSkullTicks() const {
	return skullTicks;
}

void Player::setSkullTicks(int64_t ticks) {
	skullTicks = ticks;
}

void Player::refreshSkullTicksFromLastKill() {
	const auto info = computeSkullTimeFromLastKill();
	setSkullTicks(info.remainingSeconds);
}

void Player::updateLastKillTimeCache(time_t killTime) {
	if (killTime <= 0) {
		return;
	}

	m_lastKillTimeCache = std::max<int64_t>(m_lastKillTimeCache, killTime);
	m_lastKillTimeCached = true;
}

Player::SkullTimeInfo Player::computeSkullTimeFromLastKill() const {
	SkullTimeInfo info;
	int64_t ticks = skullTicks;

	if (ticks == 0 && (getSkull() == SKULL_RED || getSkull() == SKULL_BLACK)) {
		int64_t lastKillTime = 0;
		if (m_lastKillTimeCached) {
			lastKillTime = m_lastKillTimeCache;
		} else {
			for (const auto &kill : unjustifiedKills) {
				lastKillTime = std::max<int64_t>(lastKillTime, kill.time);
			}

			m_lastKillTimeCache = lastKillTime;
			m_lastKillTimeCached = true;
		}

		if (lastKillTime > 0) {
			const int64_t now = getTimeNow();
			const int64_t duration = static_cast<int64_t>(g_configManager().getNumber(getSkull() == SKULL_RED ? RED_SKULL_DURATION : BLACK_SKULL_DURATION)) * 24 * 60 * 60;
			ticks = std::max<int64_t>(0, duration - (now - lastKillTime));
		}
	}

	info.remainingSeconds = ticks;
	if (ticks > 0) {
		info.remainingDays = static_cast<uint8_t>(std::min(std::ceil(static_cast<double>(ticks) / (24 * 60 * 60)), 255.0));
	}

	return info;
}

bool Player::hasAttacked(const std::shared_ptr<Player> &attacked) const {
	if (hasFlag(PlayerFlags_t::NotGainInFight) || !attacked) {
		return false;
	}

	return attackedSet.contains(attacked->guid);
}

bool Player::initiatedAttackAgainst(const std::shared_ptr<Player> &attacked) const {
	return hasAttacked(attacked) && !retaliatedSet.contains(attacked->guid);
}

const phmap::flat_hash_set<uint32_t> &Player::getAttackedPlayerGuids() const {
	return attackedSet;
}

const phmap::flat_hash_set<uint32_t> &Player::getAttackerPlayerGuids() const {
	return attackerSet;
}

void Player::addAttacked(const std::shared_ptr<Player> &attacked) {
	if (hasFlag(PlayerFlags_t::NotGainInFight) || !attacked || attacked == getPlayer()) {
		return;
	}

	const auto [iterator, inserted] = attackedSet.emplace(attacked->guid);
	(void)iterator;
	if (inserted) {
		// Record who started the exchange once, even if both players keep hitting back.
		if (ExpertPvp::isEnabled() && attacked->attackedSet.contains(guid)) {
			retaliatedSet.emplace(attacked->guid);
		}
		(void)attacked->attackerSet.emplace(guid);
	}
}

void Player::removeAttacked(const std::shared_ptr<Player> &attacked) {
	if (!attacked || attacked == getPlayer()) {
		return;
	}

	if (attackedSet.erase(attacked->guid) == 0) {
		return;
	}

	retaliatedSet.erase(attacked->guid);
	const bool removed = attacked->attackerSet.erase(guid) != 0;
	if (ExpertPvp::isEnabled()) {
		if (removed) {
			attacked->sendOpenPvpSituations();
		}
		ExpertPvp::refreshVisibleSituationMarks(static_self_cast<Player>(), attacked);
	}
}

void Player::clearAttacked() {
	const bool shouldRefreshExpertMarks = ExpertPvp::isEnabled() && !attackedSet.empty();
	for (const auto attackedGuid : attackedSet) {
		if (const auto &attacked = g_game().getPlayerByGUID(attackedGuid)) {
			if (attacked->attackerSet.erase(guid) != 0 && shouldRefreshExpertMarks) {
				attacked->sendOpenPvpSituations();
			}
		}
	}
	attackedSet.clear();
	retaliatedSet.clear();
	if (shouldRefreshExpertMarks) {
		ExpertPvp::refreshAllVisibleSituationMarks();
	}
}

void Player::addUnjustifiedDead(const std::shared_ptr<Player> &attacked, double weight) {
	if (hasFlag(PlayerFlags_t::NotGainInFight) || attacked == getPlayer() || g_game().getWorldType() == WORLD_TYPE_PVP_ENFORCED) {
		return;
	}

	sendTextMessage(MESSAGE_EVENT_ADVANCE, "Warning! The murder of " + attacked->getName() + " was not justified.");

	const auto killTime = time(nullptr);
	unjustifiedKills.emplace_back(attacked->getGUID(), killTime, true, weight);
	updateLastKillTimeCache(killTime);

	double dayKills = 0;
	double weekKills = 0;
	double monthKills = 0;

	const bool expert = ExpertPvp::isEnabled();
	for (const auto &kill : unjustifiedKills) {
		const auto diff = time(nullptr) - kill.time;
		if (diff <= (expert ? 24 : 4) * 60 * 60) {
			dayKills += expert ? kill.weight : 1.0;
		}
		if (diff <= 7 * 24 * 60 * 60) {
			weekKills += expert ? kill.weight : 1.0;
		}
		if (diff <= 30 * 24 * 60 * 60) {
			monthKills += expert ? kill.weight : 1.0;
		}
	}

	const auto reachesThreshold = [&](int multiplier) {
		constexpr double tolerance = 1e-9;
		return dayKills + tolerance >= multiplier * g_configManager().getNumber(DAY_KILLS_TO_RED)
			|| weekKills + tolerance >= multiplier * g_configManager().getNumber(WEEK_KILLS_TO_RED)
			|| monthKills + tolerance >= multiplier * g_configManager().getNumber(MONTH_KILLS_TO_RED);
	};
	if (getSkull() != SKULL_BLACK) {
		if (reachesThreshold(2)) {
			setSkull(SKULL_BLACK);
			// start black skull time
			skullTicks = static_cast<int64_t>(g_configManager().getNumber(BLACK_SKULL_DURATION)) * 24 * 60 * 60;
		} else if (reachesThreshold(1)) {
			setSkull(SKULL_RED);
			// reset red skull time
			skullTicks = static_cast<int64_t>(g_configManager().getNumber(RED_SKULL_DURATION)) * 24 * 60 * 60;
		}
	}

	sendUnjustifiedPoints();
}

void Player::sendCreatureEmblem(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendCreatureEmblem(creature);
	}
}

void Player::sendCreatureSkull(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendCreatureSkull(creature);
	}
}

void Player::checkSkullTicks(int64_t ticks) {
	const int64_t newTicks = skullTicks - ticks;
	if (newTicks < 0) {
		skullTicks = 0;
	} else {
		skullTicks = newTicks;
	}

	if ((skull == SKULL_RED || skull == SKULL_BLACK) && skullTicks < 1 && !hasCondition(CONDITION_INFIGHT)) {
		setSkull(SKULL_NONE);
	}
}

void Player::updateBaseSpeed() {
	const uint16_t maxSpeed = hasFlag(PlayerFlags_t::SetMaxSpeed) ? PLAYER_MAX_STAFF_SPEED : PLAYER_MAX_SPEED;
	if (!hasFlag(PlayerFlags_t::SetMaxSpeed)) {
		const uint32_t computedSpeed = vocation->getBaseSpeed() + (level - 1);
		baseSpeed = static_cast<uint16_t>(std::min<uint32_t>(computedSpeed, maxSpeed));
	} else {
		baseSpeed = maxSpeed;
	}
}

bool Player::isPromoted() const {
	const uint16_t promotedVocation = g_vocations().getPromotedVocation(vocation->getId());
	return promotedVocation == VOCATION_NONE && vocation->getId() != promotedVocation;
}

uint32_t Player::getAttackSpeed() const {
	return vocation->getAttackSpeed();
}

double Player::getLostPercent() const {
	int32_t blessingCount = 0;
	const uint8_t maxBlessing = 8;
	for (int i = 2; i <= maxBlessing; i++) {
		if (hasBlessing(i)) {
			blessingCount++;
		}
	}

	int32_t deathLosePercent = g_configManager().getNumber(DEATH_LOSE_PERCENT);
	if (deathLosePercent != -1) {
		if (isPromoted()) {
			deathLosePercent -= 3;
		}

		deathLosePercent -= blessingCount;
		return std::max<int32_t>(0, deathLosePercent) / 100.;
	}

	bool isRetro = ExpertPvp::isRetroPvpWorldType();
	const auto factor = (isRetro ? 6.31 : 8);
	double percentReduction = (blessingCount * factor) / 100.;

	double lossPercent;
	if (level >= 24) {
		const double tmpLevel = level + (levelPercent / 100.);
		lossPercent = ((tmpLevel + 50) * 50 * ((tmpLevel * tmpLevel) - (5 * tmpLevel) + 8)) / experience;
	} else {
		percentReduction = (percentReduction >= 0.40 ? 0.50 : percentReduction);
		lossPercent = 10;
	}

	g_logger().debug("[{}] - lossPercent {}", __FUNCTION__, lossPercent);
	g_logger().debug("[{}] - before promotion {}", __FUNCTION__, percentReduction);

	if (isPromoted()) {
		percentReduction += 30 / 100.;
		g_logger().debug("[{}] - after promotion {}", __FUNCTION__, percentReduction);
	}

	g_logger().debug("[{}] - total lost percent {}", __FUNCTION__, (lossPercent * (1 - percentReduction)) / 100.);

	return (lossPercent * (1 - percentReduction)) / 100.;
}

[[nodiscard]] const std::string &Player::getGuildNick() const {
	return guildNick;
}

void Player::setGuildNick(std::string nick) {
	guildNick = std::move(nick);
}

bool Player::isInWar(const std::shared_ptr<Player> &player) const {
	if (!player || !guild) {
		return false;
	}

	const auto playerGuild = player->getGuild();
	if (!playerGuild) {
		return false;
	}

	return isInWarList(playerGuild->getId()) && player->isInWarList(guild->getId());
}

bool Player::isInWarList(uint32_t guildId) const {
	return std::ranges::find(guildWarVector, guildId) != guildWarVector.end();
}

uint32_t Player::getMagicLevel() const {
	uint32_t magic = std::max<int32_t>(0, getLoyaltyMagicLevel() + varStats[STAT_MAGICPOINTS]);
	// Wheel of destiny magic bonus
	magic += m_wheelPlayer.getStat(WheelStat_t::MAGIC); // Regular bonus
	magic += m_wheelPlayer.getMajorStatConditional("Positional Tactics", WheelMajor_t::MAGIC); // Revelation bonus
	magic += m_weaponProficiency.getSkillBonus(SKILL_MAGLEVEL);
	return magic;
}

uint32_t Player::getLoyaltyMagicLevel() const {
	uint32_t level = getBaseMagicLevel();
	absl::uint128 currReqMana = vocation->getReqMana(level);
	absl::uint128 nextReqMana = vocation->getReqMana(level + 1);
	if (currReqMana >= nextReqMana) {
		// player has reached max magic level
		return level;
	}

	absl::uint128 spent = manaSpent;
	const absl::uint128 totalMana = vocation->getTotalMana(level) + spent;
	absl::uint128 loyaltyMana = (totalMana * getLoyaltyBonus()) / 100;
	while ((spent + loyaltyMana) >= nextReqMana) {
		loyaltyMana -= nextReqMana - spent;
		level++;
		spent = 0;

		currReqMana = nextReqMana;
		nextReqMana = vocation->getReqMana(level + 1);
		if (currReqMana >= nextReqMana) {
			loyaltyMana = 0;
			break;
		}
	}
	return level;
}

int32_t Player::getMaxHealth() const {
	return std::max<int32_t>(1, healthMax + varStats[STAT_MAXHITPOINTS] + m_wheelPlayer.getStat(WheelStat_t::HEALTH));
}

uint32_t Player::getMaxMana() const {
	return std::max<int32_t>(0, manaMax + varStats[STAT_MAXMANAPOINTS] + m_wheelPlayer.getStat(WheelStat_t::MANA));
}

bool Player::hasExtraSwing() {
	return lastAttack > 0 && !checkLastAttackWithin(getAttackSpeed());
}

uint16_t Player::getSkillLevel(skills_t skill) const {
	if (skill == SKILL_MAGLEVEL) {
		return static_cast<uint16_t>(std::min<uint32_t>(getMagicLevel(), std::numeric_limits<uint16_t>::max()));
	}

	const auto skillIndex = static_cast<int32_t>(skill);
	if (skillIndex < SKILL_FIRST || skillIndex > SKILL_LAST) {
		g_logger().error("[{}] Invalid skill type {}.", __FUNCTION__, skillIndex);
		return 0;
	}

	auto skillLevel = getLoyaltySkill(skill);
	skillLevel = std::max<int32_t>(0, skillLevel + varSkills[skill]);

	const auto &maxValuePerSkill = getMaxValuePerSkill();
	if (const auto it = maxValuePerSkill.find(skill);
	    it != maxValuePerSkill.end()) {
		skillLevel = std::min<int32_t>(it->second, skillLevel);
	}

	// Wheel of destiny
	if (skill == SKILL_FIST) {
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::FIST);
	} else if (skill >= SKILL_CLUB && skill <= SKILL_AXE) {
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::MELEE);
		skillLevel += m_wheelPlayer.getMajorStatConditional("Battle Instinct", WheelMajor_t::MELEE);
	} else if (skill == SKILL_DISTANCE) {
		skillLevel += m_wheelPlayer.getMajorStatConditional("Positional Tactics", WheelMajor_t::DISTANCE);
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::DISTANCE);
	} else if (skill == SKILL_SHIELD) {
		skillLevel += m_wheelPlayer.getMajorStatConditional("Battle Instinct", WheelMajor_t::SHIELD);
	} else if (skill == SKILL_LIFE_LEECH_AMOUNT) {
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::LIFE_LEECH);
	} else if (skill == SKILL_MANA_LEECH_AMOUNT) {
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::MANA_LEECH);
	} else if (skill == SKILL_CRITICAL_HIT_DAMAGE) {
		skillLevel += m_wheelPlayer.getStat(WheelStat_t::CRITICAL_DAMAGE);
		skillLevel += m_wheelPlayer.getMajorStatConditional("Ballistic Mastery", WheelMajor_t::CRITICAL_DMG);
		skillLevel += m_wheelPlayer.checkAvatarSkill(WheelAvatarSkill_t::CRITICAL_DAMAGE);
		skillLevel += m_weaponProficiency.getGeneralCritical().damage * 10000;
	} else if (skill == SKILL_CRITICAL_HIT_CHANCE) {
		skillLevel += m_weaponProficiency.getGeneralCritical().chance * 10000;
	}

	// Weapon proficiency
	const auto weaponProficiencySkill = m_weaponProficiency.getSkillBonus(skill);
	skillLevel += weaponProficiencySkill;

	const int32_t avatarCritChance = m_wheelPlayer.checkAvatarSkill(WheelAvatarSkill_t::CRITICAL_CHANCE);
	if (skill == SKILL_CRITICAL_HIT_CHANCE && avatarCritChance > 0) {
		skillLevel = avatarCritChance; // 100%
	}

	uint32_t stanceMultiplier = 100;
	if (isStanceActive(133) && (skill == SKILL_SWORD || skill == SKILL_AXE || skill == SKILL_CLUB)) {
		stanceMultiplier = 125;
	} else if (isStanceActive(132) && skill == SKILL_SHIELD) {
		stanceMultiplier = 130;
	} else if (isStanceActive(313) && skill == SKILL_DISTANCE) {
		stanceMultiplier = 132;
	}
	if (stanceMultiplier != 100) {
		const uint64_t boostedSkill = static_cast<uint64_t>(skillLevel) * stanceMultiplier / 100;
		skillLevel = static_cast<uint16_t>(std::min<uint64_t>(boostedSkill, std::numeric_limits<uint16_t>::max()));
	}

	if (skill == SKILL_FIST && isStanceActive(275)) {
		const uint64_t bonus = static_cast<uint64_t>(getBaseSkill(SKILL_FIST)) * (hasCondition(CONDITION_SERENE) ? 16 : 8) / 100;
		skillLevel = static_cast<uint16_t>(std::min<uint64_t>(static_cast<uint64_t>(skillLevel) + bonus, std::numeric_limits<uint16_t>::max()));
	}

	return std::min<uint16_t>(std::numeric_limits<uint16_t>::max(), std::max<uint16_t>(0, static_cast<uint16_t>(skillLevel)));
}

bool Player::isAccessPlayer() const {
	return group->access;
}

bool Player::isPlayerGroup() const {
	return group->id <= GROUP_TYPE_SENIORTUTOR;
}

bool Player::isPremium() const {
	if (g_configManager().getBoolean(FREE_PREMIUM) || hasFlag(PlayerFlags_t::IsAlwaysPremium)) {
		return true;
	}

	if (!account) {
		return false;
	}

	return account->getPremiumRemainingDays() > 0 || account->getPremiumLastDay() > getTimeNow();
}

uint32_t Player::getPremiumDays() const {
	return account->getPremiumRemainingDays();
}

time_t Player::getPremiumLastDay() const {
	return account->getPremiumLastDay();
}

bool Player::isVip() const {
	return g_configManager().getBoolean(VIP_SYSTEM_ENABLED) && (getPremiumDays() > 0 || getPremiumLastDay() > getTimeNow());
}

void Player::setTibiaCoins(int32_t v) {
	coinBalance = v;
}

void Player::setCleavePercent(int32_t value) {
	cleavePercent = std::max(0, cleavePercent + value);
}

int32_t Player::getPerfectShotDamage(uint8_t range, bool useCharges) const {
	int32_t result = 0;
	auto it = perfectShot.find(range);
	if (it != perfectShot.end()) {
		result = it->second;
	}

	result += static_cast<int32_t>(std::lround(weaponProficiency().getPerfectShotBonus(range)));

	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities || itemType.abilities->perfectShotRange == 0 || itemType.abilities->perfectShotDamage == 0) {
			continue;
		}
		uint8_t perfectShotRange = itemType.abilities->perfectShotRange;

		if (perfectShotRange == range) {
			result += itemType.abilities->perfectShotDamage;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::setPerfectShotDamage(uint8_t range, int32_t damage) {
	int32_t actualDamage = getPerfectShotDamage(range);
	const bool aboveZero = (actualDamage != 0);
	actualDamage += damage;
	if (actualDamage == 0 && aboveZero) {
		perfectShot.erase(range);
	} else {
		perfectShot[range] = actualDamage;
	}
}

int32_t Player::getSpecializedMagicLevel(CombatType_t combat, bool useCharges) const {
	int32_t result = specializedMagicLevel[combatTypeToIndex(combat)];
	result += m_wheelPlayer.getSpecializedMagic(combat);
	result += m_weaponProficiency.getSpecializedMagic(combat);
	if (isStanceActive(314) && (combat == COMBAT_HOLYDAMAGE || combat == COMBAT_HEALING)) {
		result += getSkillLevel(SKILL_DISTANCE) * 6 / 100;
	}
	if (isStanceActive(319) && (combat == COMBAT_ICEDAMAGE || combat == COMBAT_EARTHDAMAGE)) {
		result += getMagicLevel() * 10 / 100;
	}
	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities) {
			continue;
		}

		const int32_t specialized_magic_level = itemType.abilities->specializedMagicLevel[combatTypeToIndex(combat)];
		if (specialized_magic_level > 0) {
			result += specialized_magic_level;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::setSpecializedMagicLevel(CombatType_t combat, int32_t value) {
	specializedMagicLevel[combatTypeToIndex(combat)] = std::max(0, specializedMagicLevel[combatTypeToIndex(combat)] + value);
}

int32_t Player::getMagicShieldCapacityFlat(bool useCharges) const {
	int32_t result = magicShieldCapacityFlat;
	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities) {
			continue;
		}

		const int32_t magicCapacity = itemType.abilities->magicShieldCapacityFlat;
		if (magicCapacity != 0) {
			result += magicCapacity;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::setMagicShieldCapacityFlat(int32_t value) {
	magicShieldCapacityFlat += value;
}

int32_t Player::getMagicShieldCapacityPercent(bool useCharges) const {
	int32_t result = magicShieldCapacityPercent;
	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities) {
			continue;
		}

		const int32_t magicPercent = itemType.abilities->magicShieldCapacityPercent;
		if (magicPercent != 0) {
			result += magicPercent;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::setMagicShieldCapacityPercent(int32_t value) {
	magicShieldCapacityPercent += value;
}

double_t Player::getReflectPercent(CombatType_t combat, bool useCharges) const {
	double_t result = reflectPercent[combatTypeToIndex(combat)];
	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities) {
			continue;
		}

		double_t reflectPercent = itemType.abilities->reflectPercent[combatTypeToIndex(combat)];
		if (reflectPercent != 0) {
			result += reflectPercent;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

int32_t Player::getReflectFlat(CombatType_t combat, bool useCharges) const {
	int32_t result = reflectFlat[combatTypeToIndex(combat)];
	for (const auto &item : getEquippedItems()) {
		const ItemType &itemType = Item::items[item->getID()];
		if (!itemType.abilities) {
			continue;
		}

		const int32_t reflectFlat = itemType.abilities->reflectFlat[combatTypeToIndex(combat)];
		if (reflectFlat != 0) {
			result += reflectFlat;
			const uint16_t charges = item->getCharges();
			if (useCharges && charges != 0) {
				g_game().transformItem(item, item->getID(), charges - 1);
			}
		}
	}

	return result;
}

void Player::setTransferableTibiaCoins(int32_t v) {
	coinTransferableBalance = v;
}

PartyShields_t Player::getPartyShield(const std::shared_ptr<Player> &player) {
	if (!player) {
		return SHIELD_NONE;
	}

	if (m_party) {
		if (m_party->getLeader() == player) {
			if (m_party->isSharedExperienceActive()) {
				if (m_party->isSharedExperienceEnabled()) {
					return SHIELD_YELLOW_SHAREDEXP;
				}

				if (m_party->canUseSharedExperience(player)) {
					return SHIELD_YELLOW_NOSHAREDEXP;
				}

				return SHIELD_YELLOW_NOSHAREDEXP_BLINK;
			}

			return SHIELD_YELLOW;
		}

		if (player->m_party == m_party) {
			if (m_party->isSharedExperienceActive()) {
				if (m_party->isSharedExperienceEnabled()) {
					return SHIELD_BLUE_SHAREDEXP;
				}

				if (m_party->canUseSharedExperience(player)) {
					return SHIELD_BLUE_NOSHAREDEXP;
				}

				return SHIELD_BLUE_NOSHAREDEXP_BLINK;
			}

			return SHIELD_BLUE;
		}

		if (isInviting(player)) {
			return SHIELD_WHITEBLUE;
		}
	}

	if (player->isInviting(getPlayer())) {
		return SHIELD_WHITEYELLOW;
	}

	if (player->m_party) {
		return SHIELD_GRAY;
	}

	return SHIELD_NONE;
}

bool Player::isInviting(const std::shared_ptr<Player> &player) const {
	if (!player || !m_party || m_party->getLeader().get() != this) {
		return false;
	}
	return m_party->isPlayerInvited(player);
}

bool Player::isPartner(const std::shared_ptr<Player> &player) const {
	if (!player || !m_party || player.get() == this) {
		return false;
	}
	return m_party == player->m_party;
}

void Player::sendPlayerPartyIcons(const std::shared_ptr<Player> &player) const {
	sendPartyCreatureShield(player);
	sendPartyCreatureSkull(player);
}

bool Player::addPartyInvitation(const std::shared_ptr<Party> &newParty) {
	auto it = std::ranges::find(invitePartyList, newParty);
	if (it != invitePartyList.end()) {
		return false;
	}

	invitePartyList.emplace_back(newParty);
	return true;
}

void Player::removePartyInvitation(const std::shared_ptr<Party> &remParty) {
	std::erase(invitePartyList, remParty);
}

void Player::clearPartyInvitations() {
	for (const auto &invitingParty : invitePartyList) {
		invitingParty->removeInvite(getPlayer(), false);
	}
	invitePartyList.clear();
}

GuildEmblems_t Player::getGuildEmblem(const std::shared_ptr<Player> &player) const {
	if (!player) {
		return GUILDEMBLEM_NONE;
	}

	const auto &playerGuild = player->getGuild();
	if (!playerGuild) {
		return GUILDEMBLEM_NONE;
	}

	if (player->getGuildWarVector().empty()) {
		if (guild == playerGuild) {
			return GUILDEMBLEM_MEMBER;
		}
		return GUILDEMBLEM_OTHER;
	}
	if (guild == playerGuild) {
		return GUILDEMBLEM_ALLY;
	}
	if (isInWar(player)) {
		return GUILDEMBLEM_ENEMY;
	}

	return GUILDEMBLEM_NEUTRAL;
}

uint64_t Player::getSpentMana() const {
	return manaSpent;
}

bool Player::hasFlag(PlayerFlags_t flag) const {
	return group->flags[static_cast<std::size_t>(flag)];
}

void Player::setFlag(PlayerFlags_t flag) const {
	group->flags[static_cast<std::size_t>(flag)] = true;
}

void Player::removeFlag(PlayerFlags_t flag) const {
	group->flags[static_cast<std::size_t>(flag)] = false;
}

std::shared_ptr<BedItem> Player::getBedItem() {
	return bedItem;
}

void Player::setBedItem(std::shared_ptr<BedItem> b) {
	bedItem = std::move(b);
}

void Player::sendUnjustifiedPoints() const {
	if (client) {
		double dayKills = 0;
		double weekKills = 0;
		double monthKills = 0;

		const bool expert = ExpertPvp::isEnabled();
		for (const auto &kill : unjustifiedKills) {
			const auto diff = time(nullptr) - kill.time;
			if (diff <= 24 * 60 * 60) {
				dayKills += expert ? kill.weight : 1.0;
			}
			if (diff <= 7 * 24 * 60 * 60) {
				weekKills += expert ? kill.weight : 1.0;
			}
			if (diff <= 30 * 24 * 60 * 60) {
				monthKills += expert ? kill.weight : 1.0;
			}
		}

		const bool isRedOrBlack = getSkull() == SKULL_RED || getSkull() == SKULL_BLACK;

		const double dayMax = static_cast<double>((isRedOrBlack ? 2 : 1) * g_configManager().getNumber(DAY_KILLS_TO_RED));
		const double weekMax = static_cast<double>((isRedOrBlack ? 2 : 1) * g_configManager().getNumber(WEEK_KILLS_TO_RED));
		const double monthMax = static_cast<double>((isRedOrBlack ? 2 : 1) * g_configManager().getNumber(MONTH_KILLS_TO_RED));

		const double dayProgressRaw = dayMax > 0 ? std::round(dayKills / dayMax * 100.0) : 0.0;
		const double weekProgressRaw = weekMax > 0 ? std::round(weekKills / weekMax * 100.0) : 0.0;
		const double monthProgressRaw = monthMax > 0 ? std::round(monthKills / monthMax * 100.0) : 0.0;
		const uint8_t dayProgress = static_cast<uint8_t>(std::min(dayProgressRaw, 100.0));
		const uint8_t weekProgress = static_cast<uint8_t>(std::min(weekProgressRaw, 100.0));
		const uint8_t monthProgress = static_cast<uint8_t>(std::min(monthProgressRaw, 100.0));
		// Round up, so a fraction of a frag still left is not shown as zero.
		const auto killsLeft = [](double max, double kills) {
			constexpr double tolerance = 1e-9;
			return static_cast<uint8_t>(std::clamp(max > 0 ? std::ceil(max - kills - tolerance) : 0.0, 0.0, 255.0));
		};
		const uint8_t dayLeft = killsLeft(dayMax, dayKills);
		const uint8_t weekLeft = killsLeft(weekMax, weekKills);
		const uint8_t monthLeft = killsLeft(monthMax, monthKills);
		const auto info = computeSkullTimeFromLastKill();
		client->sendUnjustifiedPoints(dayProgress, dayLeft, weekProgress, weekLeft, monthProgress, monthLeft, info.remainingDays);
	}
}

void Player::sendOpenPvpSituations() {
	if (client) {
		auto count = attackedSet.size();
		if (ExpertPvp::isEnabled()) {
			for (const auto guid : attackerSet) {
				if (!attackedSet.contains(guid)) {
					++count;
				}
			}
		}
		client->sendOpenPvpSituations(static_cast<uint8_t>(std::min(count, static_cast<size_t>(std::numeric_limits<uint8_t>::max()))));
	}
}

uint8_t Player::getLastMount() const {
	const int32_t value = getStorageValue(PSTRG_MOUNTS_CURRENTMOUNT);
	if (value > 0) {
		return static_cast<uint8_t>(value);
	}
	const auto lastMount = kv()->get("last-mount");
	if (!lastMount.has_value()) {
		return 0;
	}

	return static_cast<uint8_t>(lastMount->get<int>());
}

uint8_t Player::getCurrentMount() const {
	const int32_t value = getStorageValue(PSTRG_MOUNTS_CURRENTMOUNT);
	if (value > 0) {
		return value;
	}
	return 0;
}

void Player::setCurrentMount(uint8_t mount) {
	addStorageValue(PSTRG_MOUNTS_CURRENTMOUNT, mount);
}

bool Player::hasAnyMount() const {
	const auto &mounts = g_game().mounts->getMounts();
	return std::ranges::any_of(mounts, [&](const auto &mount) {
		return hasMount(mount);
	});
}

uint8_t Player::getRandomMountId() const {
	std::vector<uint8_t> playerMounts;
	const auto mounts = g_game().mounts->getMounts();
	for (const auto &mount : mounts) {
		if (hasMount(mount)) {
			playerMounts.emplace_back(mount->id);
		}
	}

	if (playerMounts.empty()) {
		return 0;
	}

	const auto randomIndex = uniform_random(0, static_cast<int32_t>(playerMounts.size() - 1));
	if (randomIndex >= 0 && static_cast<size_t>(randomIndex) < playerMounts.size()) {
		return playerMounts[randomIndex];
	}

	return 0;
}

bool Player::toggleMount(bool mount) {
	if ((OTSYS_TIME() - lastToggleMount) < 3000 && !wasMounted) {
		sendCancelMessage(RETURNVALUE_YOUAREEXHAUSTED);
		return false;
	}

	if (isWearingSupportOutfit()) {
		return false;
	}

	if (mount) {
		if (!g_game().outfitSupportsMount(defaultOutfit.lookType)) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
			return false;
		}

		if (isMounted()) {
			return false;
		}

		const auto &tile = getTile();
		if (!g_configManager().getBoolean(TOGGLE_MOUNT_IN_PZ) && !group->access && tile && tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
			sendCancelMessage(RETURNVALUE_ACTIONNOTPERMITTEDINPROTECTIONZONE);
			return false;
		}

		const auto &playerOutfit = Outfits::getInstance().getOutfitByLookType(getPlayer(), defaultOutfit.lookType);
		if (!playerOutfit) {
			return false;
		}

		uint8_t currentMountId = getLastMount();
		if (currentMountId == 0) {
			sendOutfitWindow();
			return false;
		}

		if (isRandomMounted()) {
			currentMountId = getRandomMountId();
		}

		const auto &currentMount = g_game().mounts->getMountByID(currentMountId);
		if (!currentMount) {
			return false;
		}

		if (!hasMount(currentMount)) {
			setCurrentMount(0);
			kv()->set("last-mount", 0);
			sendOutfitWindow();
			return false;
		}

		if (currentMount->premium && !isPremium()) {
			sendCancelMessage(RETURNVALUE_YOUNEEDPREMIUMACCOUNT);
			return false;
		}

		if (hasCondition(CONDITION_OUTFIT)) {
			sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
			return false;
		}

		defaultOutfit.lookMount = currentMount->clientId;
		setCurrentMount(currentMount->id);
		kv()->set("last-mount", currentMount->id);

		if (currentMount->speed != 0) {
			g_game().changeSpeed(static_self_cast<Player>(), currentMount->speed);
		}
	} else {
		if (!isMounted()) {
			return false;
		}

		dismount();
	}

	g_game().internalCreatureChangeOutfit(static_self_cast<Player>(), defaultOutfit);
	lastToggleMount = OTSYS_TIME();
	return true;
}

bool Player::tameMount(uint8_t mountId) {
	if (!g_game().mounts->getMountByID(mountId)) {
		return false;
	}

	const uint8_t tmpMountId = mountId - 1;
	const uint32_t key = PSTRG_MOUNTS_RANGE_START + (tmpMountId / 31);

	int32_t value = getStorageValue(key);
	if (value != -1) {
		value |= (1 << (tmpMountId % 31));
	} else {
		value = (1 << (tmpMountId % 31));
	}

	addStorageValue(key, value);
	return true;
}

bool Player::untameMount(uint8_t mountId) {
	if (!g_game().mounts->getMountByID(mountId)) {
		return false;
	}

	const uint8_t tmpMountId = mountId - 1;
	const uint32_t key = PSTRG_MOUNTS_RANGE_START + (tmpMountId / 31);

	int32_t value = getStorageValue(key);
	if (value == -1) {
		return true;
	}

	value &= ~(1 << (tmpMountId % 31));
	addStorageValue(key, value);

	if (getCurrentMount() == mountId) {
		if (isMounted()) {
			dismount();
			g_game().internalCreatureChangeOutfit(static_self_cast<Player>(), defaultOutfit);
		}

		setCurrentMount(0);
		kv()->set("last-mount", 0);
	}

	return true;
}

bool Player::hasMount(const std::shared_ptr<Mount> &mount) const {
	if (isAccessPlayer()) {
		return true;
	}

	if (mount->premium && !isPremium()) {
		return false;
	}

	return hasOwnedMount(mount);
}

bool Player::hasOwnedMount(const std::shared_ptr<Mount> &mount) const {
	const uint8_t tmpMountId = mount->id - 1;

	const int32_t value = getStorageValue(PSTRG_MOUNTS_RANGE_START + (tmpMountId / 31));
	if (value == -1) {
		return false;
	}

	return ((1 << (tmpMountId % 31)) & value) != 0;
}

void Player::dismount() {
	const auto &mount = g_game().mounts->getMountByID(getCurrentMount());
	if (mount && mount->speed > 0) {
		g_game().changeSpeed(static_self_cast<Player>(), -mount->speed);
	}

	defaultOutfit.lookMount = 0;
}

/**
 * @brief Apply offline training tries and report the final level when the skill advances.
 * @return Whether the skill level or progress changed.
 */
bool Player::addOfflineTrainingTries(skills_t skill, uint64_t tries) {
	if (tries == 0 || skill == SKILL_LEVEL) {
		return false;
	}

	bool sendUpdate = false;
	uint32_t oldSkillValue, newSkillValue;
	long double oldPercentToNextLevel, newPercentToNextLevel;

	if (skill == SKILL_MAGLEVEL) {
		uint64_t currReqMana = vocation->getReqMana(magLevel);
		uint64_t nextReqMana = vocation->getReqMana(magLevel + 1);

		if (currReqMana >= nextReqMana) {
			return false;
		}

		oldSkillValue = magLevel;
		oldPercentToNextLevel = static_cast<long double>(manaSpent * 100) / nextReqMana;

		g_events().eventPlayerOnGainSkillTries(static_self_cast<Player>(), SKILL_MAGLEVEL, tries);
		g_callbacks().executeCallback(EventCallback_t::playerOnGainSkillTries, getPlayer(), SKILL_MAGLEVEL, std::ref(tries));

		uint32_t currMagLevel = magLevel;
		while ((manaSpent + tries) >= nextReqMana) {
			tries -= nextReqMana - manaSpent;

			magLevel++;
			manaSpent = 0;

			g_creatureEvents().playerAdvance(static_self_cast<Player>(), SKILL_MAGLEVEL, magLevel - 1, magLevel);

			sendUpdate = true;
			currReqMana = nextReqMana;
			nextReqMana = vocation->getReqMana(magLevel + 1);

			if (currReqMana >= nextReqMana) {
				tries = 0;
				break;
			}
		}

		manaSpent += tries;

		if (magLevel != currMagLevel) {
			std::ostringstream ss;
			ss << "You advanced to magic level " << magLevel << '.';
			sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
			sendSkillAdvance(SKILL_MAGLEVEL, magLevel);
		}

		uint8_t newPercent;
		if (nextReqMana > currReqMana) {
			newPercent = Player::getPercentLevel(manaSpent, nextReqMana);
			newPercentToNextLevel = static_cast<long double>(manaSpent * 100) / nextReqMana;
		} else {
			newPercent = 0;
			newPercentToNextLevel = 0;
		}

		if (newPercent != magLevelPercent) {
			magLevelPercent = newPercent;
			sendUpdate = true;
		}

		newSkillValue = magLevel;
	} else {
		uint64_t currReqTries = vocation->getReqSkillTries(skill, skills[skill].level);
		uint64_t nextReqTries = vocation->getReqSkillTries(skill, skills[skill].level + 1);
		if (currReqTries >= nextReqTries) {
			return false;
		}

		oldSkillValue = skills[skill].level;
		oldPercentToNextLevel = static_cast<long double>(skills[skill].tries * 100) / nextReqTries;

		g_events().eventPlayerOnGainSkillTries(static_self_cast<Player>(), skill, tries);
		g_callbacks().executeCallback(EventCallback_t::playerOnGainSkillTries, getPlayer(), skill, tries);
		uint32_t currSkillLevel = skills[skill].level;

		while ((skills[skill].tries + tries) >= nextReqTries) {
			tries -= nextReqTries - skills[skill].tries;

			skills[skill].level++;
			skills[skill].tries = 0;
			skills[skill].percent = 0;

			g_creatureEvents().playerAdvance(static_self_cast<Player>(), skill, (skills[skill].level - 1), skills[skill].level);

			sendUpdate = true;
			currReqTries = nextReqTries;
			nextReqTries = vocation->getReqSkillTries(skill, skills[skill].level + 1);

			if (currReqTries >= nextReqTries) {
				tries = 0;
				break;
			}
		}

		skills[skill].tries += tries;

		if (currSkillLevel != skills[skill].level) {
			std::ostringstream ss;
			ss << "You advanced to " << getSkillName(skill) << " level " << skills[skill].level << '.';
			sendTextMessage(MESSAGE_EVENT_ADVANCE, ss.str());
			if (skill == SKILL_LEVEL) {
				sendTakeScreenshot(SCREENSHOT_TYPE_LEVELUP);
			} else {
				sendSkillAdvance(skill, skills[skill].level);
			}
		}

		uint8_t newPercent;
		if (nextReqTries > currReqTries) {
			newPercent = Player::getPercentLevel(skills[skill].tries, nextReqTries);
			newPercentToNextLevel = static_cast<long double>(skills[skill].tries * 100) / nextReqTries;
		} else {
			newPercent = 0;
			newPercentToNextLevel = 0;
		}

		if (skills[skill].percent != newPercent) {
			skills[skill].percent = newPercent;
			sendUpdate = true;
		}

		newSkillValue = skills[skill].level;
	}

	if (sendUpdate) {
		sendSkills();
		sendStats();
	}

	std::string message = fmt::format(
		"Your {} skill changed from level {} (with {:.2f}% progress towards level {}) to level {} (with {:.2f}% progress towards level {})",
		ucwords(getSkillName(skill)),
		oldSkillValue,
		oldPercentToNextLevel,
		oldSkillValue + 1,
		newSkillValue,
		newPercentToNextLevel,
		newSkillValue + 1
	);

	sendTextMessage(MESSAGE_EVENT_ADVANCE, message);
	return sendUpdate;
}

void Player::addOfflineTrainingTime(int32_t addTime) {
	offlineTrainingTime = std::min<int32_t>(12 * 3600 * 1000, offlineTrainingTime + addTime);
}

void Player::removeOfflineTrainingTime(int32_t removeTime) {
	offlineTrainingTime = std::max<int32_t>(0, offlineTrainingTime - removeTime);
}

int32_t Player::getOfflineTrainingTime() const {
	return offlineTrainingTime;
}

int8_t Player::getOfflineTrainingSkill() const {
	return offlineTrainingSkill;
}

void Player::setOfflineTrainingSkill(int8_t skill) {
	offlineTrainingSkill = skill;
}

uint64_t Player::getBankBalance() const {
	return bankBalance;
}

void Player::setBankBalance(uint64_t balance) {
	bankBalance = balance;
}

std::shared_ptr<Town> Player::getTown() const {
	return town;
}
void Player::setTown(const std::shared_ptr<Town> &newTown) {
	this->town = newTown;
}

bool Player::hasModalWindowOpen(uint32_t modalWindowId) const {
	return std::ranges::find(modalWindows, modalWindowId) != modalWindows.end();
}

void Player::onModalWindowHandled(uint32_t modalWindowId) {
	std::erase(modalWindows, modalWindowId);
}

const Position &Player::getTemplePosition() const {
	if (!town) {
		static auto emptyPosition = Position();
		return emptyPosition;
	}

	return town->getTemplePosition();
}

void Player::clearModalWindows() {
	modalWindows.clear();
}

uint16_t Player::getHelpers() const {
	if (guild && m_party) {
		const auto &guildMembers = guild->getMembersOnline();

		stdext::vector_set<std::shared_ptr<Player>> helperSet;
		helperSet.insert(helperSet.end(), guildMembers.begin(), guildMembers.end());
		helperSet.insertAll(m_party->getMembers());
		helperSet.insertAll(m_party->getInvitees());

		helperSet.emplace(m_party->getLeader());

		return static_cast<uint16_t>(helperSet.size());
	}

	if (guild) {
		return static_cast<uint16_t>(guild->getMemberCountOnline());
	}

	if (m_party) {
		return static_cast<uint16_t>(m_party->getMemberCount() + m_party->getInvitationCount() + 1);
	}

	return 0u;
}

void Player::sendImbuementResult(const std::string &message, ShowMessageDialogType messageType) const {
	if (client) {
		client->sendImbuementResult(message, messageType);
	}
}

void Player::closeImbuementWindow() const {
	if (client) {
		client->closeImbuementWindow();
	}
}

void Player::sendPodiumWindow(const std::shared_ptr<Item> &podium, const Position &position, uint16_t itemId, uint8_t stackpos) const {
	if (client) {
		client->sendPodiumWindow(podium, position, itemId, stackpos);
	}
}

void Player::sendCloseContainer(uint8_t cid) const {
	if (client) {
		client->sendCloseContainer(cid);
	}
}

void Player::sendChannel(uint16_t channelId, const std::string &channelName, const UsersMap* channelUsers, const InvitedMap* invitedUsers) const {
	if (client) {
		client->sendChannel(channelId, channelName, channelUsers, invitedUsers);
	}
}

void Player::sendTutorial(uint8_t tutorialId) const {
	if (client) {
		client->sendTutorial(tutorialId);
	}
}

void Player::sendCyclopediaRaidMarker(const Position &position, bool active) const {
	if (client) {
		client->sendCyclopediaRaidMarker(position, active);
	}
}

void Player::sendCyclopediaDiscovery() const {
	if (client) {
		client->sendCyclopediaDiscovery();
	}
}

void Player::sendCyclopediaMapDonations() const {
	if (client) {
		client->sendCyclopediaMapDonations();
	}
}

void Player::sendAddMarker(const Position &pos, uint8_t markType, const std::string &desc) const {
	if (client) {
		client->sendAddMarker(pos, markType, desc);
	}
}

void Player::sendItemInspection(uint16_t itemId, uint8_t itemCount, const std::shared_ptr<Item> &item, bool cyclopedia) const {
	if (client) {
		client->sendItemInspection(itemId, itemCount, item, cyclopedia);
	}
}

void Player::sendCyclopediaCharacterNoData(CyclopediaCharacterInfoType_t characterInfoType, uint8_t errorCode) const {
	if (client) {
		client->sendCyclopediaCharacterNoData(characterInfoType, errorCode);
	}
}

void Player::sendCyclopediaCharacterBaseInformation() const {
	if (client) {
		client->sendCyclopediaCharacterBaseInformation();
	}
}

void Player::sendCyclopediaCharacterGeneralStats() const {
	if (client) {
		client->sendCyclopediaCharacterGeneralStats();
	}
}

void Player::sendCyclopediaCharacterRecentDeaths(uint16_t page, uint16_t pages, const std::vector<RecentDeathEntry> &entries) const {
	if (client) {
		client->sendCyclopediaCharacterRecentDeaths(page, pages, entries);
	}
}

void Player::sendCyclopediaCharacterRecentPvPKills(uint16_t page, uint16_t pages, const std::vector<RecentPvPKillEntry> &entries) const {
	if (client) {
		client->sendCyclopediaCharacterRecentPvPKills(page, pages, entries);
	}
}

void Player::sendCyclopediaCharacterAchievements(uint16_t secretsUnlocked, const std::vector<std::pair<Achievement, uint32_t>> &achievementsUnlocked) const {
	if (client) {
		client->sendCyclopediaCharacterAchievements(secretsUnlocked, achievementsUnlocked);
	}
}

void Player::sendCyclopediaCharacterItemSummary(const ItemsTierCountList &inventoryItems, const ItemsTierCountList &storeInboxItems, const StashItemList &stashItems, const ItemsTierCountList &depotBoxItems, const ItemsTierCountList &inboxItems) const {
	if (client) {
		client->sendCyclopediaCharacterItemSummary(inventoryItems, storeInboxItems, stashItems, depotBoxItems, inboxItems);
	}
}

void Player::sendCyclopediaCharacterOutfitsMounts() const {
	if (client) {
		client->sendCyclopediaCharacterOutfitsMounts();
	}
}

void Player::sendCyclopediaCharacterStoreSummary() const {
	if (client) {
		client->sendCyclopediaCharacterStoreSummary();
	}
}

void Player::sendCyclopediaCharacterInspection() const {
	if (client) {
		client->sendCyclopediaCharacterInspection();
	}
}

void Player::sendCyclopediaCharacterBadges() const {
	if (client) {
		client->sendCyclopediaCharacterBadges();
	}
}

void Player::sendCyclopediaCharacterTitles() const {
	if (client) {
		client->sendCyclopediaCharacterTitles();
	}
}

void Player::sendCyclopediaCharacterOffenceStats() const {
	if (client) {
		client->sendCyclopediaCharacterOffenceStats();
	}
}

void Player::sendCyclopediaCharacterDefenceStats() const {
	if (client) {
		client->sendCyclopediaCharacterDefenceStats();
	}
}

void Player::sendCyclopediaCharacterMiscStats() const {
	if (client) {
		client->sendCyclopediaCharacterMiscStats();
	}
}

void Player::sendHighscoresNoData() const {
	if (client) {
		client->sendHighscoresNoData();
	}
}

void Player::sendHighscores(const std::vector<HighscoreCharacter> &characters, uint8_t categoryId, uint32_t vocationId, const std::vector<HighscoreWorldType_t> &worldTypes, HighscoreBattlEyeType_t battlEyeType, uint16_t page, uint16_t pages, uint32_t updateTimer) const {
	if (client) {
		client->sendHighscores(characters, categoryId, vocationId, worldTypes, battlEyeType, page, pages, updateTimer);
	}
}

void Player::addAsyncOngoingTask(uint64_t flags) {
	asyncOngoingTasks |= flags;
}

bool Player::hasAsyncOngoingTask(uint64_t flags) const {
	return (asyncOngoingTasks & flags);
}

void Player::resetAsyncOngoingTask(uint64_t flags) {
	asyncOngoingTasks &= ~flags;
}

void Player::sendEnterWorld() const {
	if (client) {
		client->sendEnterWorld();
	}
}

void Player::sendFightModes() const {
	if (client) {
		client->sendFightModes();
	}
}

void Player::sendNetworkMessage(NetworkMessage &message) const {
	if (client) {
		client->writeToOutputBuffer(message);
	}
}

void Player::receivePing() {
	lastPong = OTSYS_TIME();
}

void Player::sendOpenStash(bool isNpc) const {
	if (client && (activeDepotLocker || isNpc)) {
		client->sendOpenStash();
	}
}

/**
 * @brief Forward a skill advance and its resulting level when a client is attached.
 */
void Player::sendSkillAdvance(skills_t skill, uint16_t skillLevel) const {
	if (client) {
		client->sendSkillAdvance(skill, skillLevel);
	}
}

void Player::sendTakeScreenshot(Screenshot_t screenshotType, uint8_t skillId, uint16_t skillLevel, const std::string &achievementName, uint16_t raceId, uint8_t bestiaryStep) const {
	if (client) {
		client->sendTakeScreenshot(screenshotType, skillId, skillLevel, achievementName, raceId, bestiaryStep);
	}
}

void Player::sendClientEventSpellUnlocked(uint32_t spellId) const {
	if (client) {
		client->sendClientEventSpellUnlocked(spellId);
	}
}

namespace {
	bool isEligiblePartyMember(const Player &player, const std::shared_ptr<Player> &member) {
		return member && member.get() != &player && !member->isRemoved() && !member->isLifeless();
	}

	bool isInGameWindow(const Player &viewer, const Player &target) {
		const auto &viewerPosition = viewer.getPosition();
		const auto &targetPosition = target.getPosition();
		if (viewerPosition.z != targetPosition.z) {
			return false;
		}

		const int32_t offsetX = static_cast<int32_t>(targetPosition.x) - static_cast<int32_t>(viewerPosition.x);
		const int32_t offsetY = static_cast<int32_t>(targetPosition.y) - static_cast<int32_t>(viewerPosition.y);
		return offsetX >= -MAP_MAX_CLIENT_VIEW_PORT_X && offsetX <= MAP_MAX_CLIENT_VIEW_PORT_X + 1
			&& offsetY >= -MAP_MAX_CLIENT_VIEW_PORT_Y && offsetY <= MAP_MAX_CLIENT_VIEW_PORT_Y + 1;
	}

	bool isVisiblePartyMember(const Player &player, const std::shared_ptr<Player> &member) {
		return isEligiblePartyMember(player, member) && isInGameWindow(player, *member);
	}

	bool hasVisiblePartyMember(const Player &player) {
		const auto &party = player.getParty();
		if (!party) {
			return false;
		}

		for (const auto &member : party->getPlayers()) {
			if (isVisiblePartyMember(player, member)) {
				return true;
			}
		}

		return false;
	}

	bool hasTooManyMonstersNearby(Player &player) {
		Spectators spectators;
		auto nearbyCreatures = spectators.find<Creature>(player.getPosition(), false, 1, 1, 1, 1);
		int count = 0;

		for (const auto &creature : nearbyCreatures) {
			const auto &monster = creature->getMonster();
			if (!monster || monster->getMaster()) {
				continue;
			}
			// Monk Adjustments (Tibia news, 01/09/2026): Serene holds with up to 7 adjacent creatures (was 5).
			if (++count >= 8) {
				return true;
			}
		}

		return false;
	}
}

void Player::updateSerenityState() {
	if (getPlayerVocationEnum() != VOCATION_MONK_CIP) {
		return;
	}

	bool isSerene = hasCondition(CONDITION_SERENE);
	const bool visiblePartyMember = hasVisiblePartyMember(*this);
	const bool tooManyMonstersNearby = visiblePartyMember && hasTooManyMonstersNearby(*this);
	const bool checkSerenity = !(visiblePartyMember && tooManyMonstersNearby);

	if (isSerene != checkSerenity) {
		setSerene(!isSerene);
	}
}

void Player::onThink(uint32_t interval) {
	Creature::onThink(interval);
	cyclopedia().sendDiscoveryEffects();

	sendPing();

	MessageBufferTicks += interval;
	if (MessageBufferTicks >= 1500) {
		MessageBufferTicks = 0;
		addMessageBuffer();
	}

	updateSerenityState();

	// Transcendence (avatar trigger)
	triggerTranscendence();
	// Momentum (cooldown resets)
	triggerMomentum();
	const auto &playerTile = getTile();
	const bool vipStaysOnline = isVip() && g_configManager().getBoolean(VIP_STAY_ONLINE);
	idleTime += interval;
	if (playerTile && !playerTile->hasFlag(TILESTATE_NOLOGOUT) && !isAccessPlayer() && !isExerciseTraining() && !vipStaysOnline) {
		const int32_t kickAfterMinutes = g_configManager().getNumber(KICK_AFTER_MINUTES);
		if (idleTime > (kickAfterMinutes * 60000) + 60000) {
			removePlayer(true);
		} else if (client && idleTime == 60000 * kickAfterMinutes) {
			std::ostringstream ss;
			ss << "There was no variation in your behaviour for " << kickAfterMinutes << " minutes. You will be disconnected in one minute if there is no change in your actions until then.";
			client->sendTextMessage(TextMessage(MESSAGE_ADMINISTRATOR, ss.str()));
		}
	}

	if (g_game().getWorldType() != WORLD_TYPE_PVP_ENFORCED) {
		checkSkullTicks(interval / 1000);
	}

	addOfflineTrainingTime(interval);
	if (lastStatsTrainingTime != getOfflineTrainingTime() / 60 / 1000) {
		sendStats();
	}

	// Wheel of destiny major spells
	wheel().onThink();

	g_callbacks().executeCallback(EventCallback_t::playerOnThink, getPlayer(), interval);
}

void Player::postAddNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &oldParent, int32_t index, CylinderLink_t link) {
	if (link == LINK_OWNER) {
		// calling movement scripts
		g_moveEvents().onPlayerEquip(getPlayer(), thing->getItem(), static_cast<Slots_t>(index), false);
	}

	if (m_batching) {
		return;
	}

	bool requireListUpdate = true;
	if (link == LINK_OWNER || link == LINK_TOPPARENT) {
		const auto &item = oldParent ? oldParent->getItem() : nullptr;
		const auto &container = item ? item->getContainer() : nullptr;
		if (container) {
			requireListUpdate = container->getHoldingPlayer() != getPlayer();
		} else {
			requireListUpdate = oldParent != getPlayer();
		}

		updateInventoryWeight();
		updateItemsLight();
		sendInventoryIds();
		sendStats();
	}

	if (const auto &item = thing->getItem()) {
		if (const auto &container = item->getContainer()) {
			onSendContainer(container);
		}

		if (shopOwner && !scheduledSaleUpdate && requireListUpdate) {
			updateSaleShopList(item);
		}
	} else if (const auto &creature = thing->getCreature()) {
		if (creature == getPlayer()) {
			closeContainersOutOfRange();
		}
	}
}

void Player::postRemoveNotification(const std::shared_ptr<Thing> &thing, const std::shared_ptr<Cylinder> &newParent, int32_t index, CylinderLink_t link) {
	if (!thing) {
		return;
	}

	const auto &thisPlayer = getPlayer();

	const auto copyThing = thing;
	const auto copyNewParent = newParent;

	if (link == LINK_OWNER) {
		if (const auto &item = copyThing->getItem()) {
			if (g_moveEvents().onPlayerDeEquip(thisPlayer, item, static_cast<Slots_t>(index)) == 0) {
				return;
			}
		}
	}

	if (m_batching) {
		return;
	}

	bool requireListUpdate = true;

	if (link == LINK_OWNER || link == LINK_TOPPARENT) {
		const auto &item = copyNewParent ? copyNewParent->getItem() : nullptr;
		const auto &container = item ? item->getContainer() : nullptr;
		if (container) {
			requireListUpdate = container->getHoldingPlayer() != thisPlayer;
		} else {
			requireListUpdate = copyNewParent != thisPlayer;
		}

		updateInventoryWeight();
		updateItemsLight();
		sendInventoryIds();
		sendStats();
	}

	if (const auto &item = copyThing->getItem()) {
		if (const auto &container = item->getContainer()) {
			if (container->getTopParent() != thisPlayer) {
				checkLootContainers(container);
			}
			if (shouldCloseContainer(container)) {
				autoCloseContainers(container);
			} else {
				onSendContainer(container);
			}
		}

		// force list update if item exists tier
		if (item->getTier() > 0 && !requireListUpdate) {
			requireListUpdate = true;
		}

		if (shopOwner && !scheduledSaleUpdate && requireListUpdate) {
			updateSaleShopList(item);
		}
	}
}

void Player::sendUpdateTile(const std::shared_ptr<Tile> &updateTile, const Position &pos) const {
	if (client) {
		client->sendUpdateTile(updateTile, pos);
	}
}

void Player::sendChannelMessage(const std::string &author, const std::string &text, SpeakClasses type, uint16_t channel) const {
	if (client) {
		client->sendChannelMessage(author, text, type, channel);
	}
}

void Player::sendChannelEvent(uint16_t channelId, const std::string &playerName, ChannelEvent_t channelEvent) const {
	if (client) {
		client->sendChannelEvent(channelId, playerName, channelEvent);
	}
}

void Player::sendCreatureAppear(const std::shared_ptr<Creature> &creature, const Position &pos, bool isLogin) {
	if (!creature) {
		return;
	}

	auto tile = creature->getTile();
	if (!tile || !client) {
		return;
	}

	int32_t stackpos = tile->getClientIndexOfCreature(static_self_cast<Player>(), creature);
	// The player's own appear (0x17 + map description) does not use the stackpos. Replacing it with a tile update
	// when 10+ creatures share the tile (a crowded temple) left the client stuck on "connecting".
	if (creature != getPlayer() && (stackpos < 0 || stackpos >= 10)) {
		sendUpdateTile(tile, pos);
		return;
	}

	client->sendAddCreature(creature, pos, stackpos, isLogin);
}
void Player::sendCreatureMove(const std::shared_ptr<Creature> &creature, const Position &newPos, int32_t newStackPos, const Position &oldPos, int32_t oldStackPos, bool teleport) const {
	if (client) {
		client->sendMoveCreature(creature, newPos, newStackPos, oldPos, oldStackPos, teleport);
	}
}

void Player::sendCreatureTurn(const std::shared_ptr<Creature> &creature) {
	if (!creature) {
		return;
	}

	auto tile = creature->getTile();
	if (!tile) {
		return;
	}

	if (client && canSeeCreature(creature)) {
		int32_t stackpos = tile->getClientIndexOfCreature(static_self_cast<Player>(), creature);

		if (stackpos < 0 || stackpos >= 10) {
			sendUpdateTile(tile, creature->getPosition());
			return;
		}

		client->sendCreatureTurn(creature, stackpos);
	}
}

void Player::sendCreatureSay(const std::shared_ptr<Creature> &creature, SpeakClasses type, const std::string &text, const Position* pos) const {
	if (client) {
		client->sendCreatureSay(creature, type, text, pos);
	}
}

void Player::sendCreatureReload(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->reloadCreature(creature);
	}
}

void Player::sendPrivateMessage(const std::shared_ptr<Player> &speaker, SpeakClasses type, const std::string &text) const {
	if (client) {
		client->sendPrivateMessage(speaker, type, text);
	}
}

void Player::sendCreatureSquare(const std::shared_ptr<Creature> &creature, SquareColor_t color) const {
	if (client) {
		client->sendCreatureSquare(creature, color);
	}
}

void Player::sendCreatureMark(const std::shared_ptr<Creature> &creature, CreatureMark_t mark) const {
	if (client) {
		client->sendCreatureMark(creature, mark);
	}
}

void Player::sendCreatureChangeOutfit(const std::shared_ptr<Creature> &creature, const Outfit_t &outfit) const {
	if (client) {
		client->sendCreatureOutfit(creature, outfit);
	}
}

void Player::sendCreatureChangeVisible(const std::shared_ptr<Creature> &creature, bool visible) {
	if (!client || !creature) {
		return;
	}

	if (creature->getPlayer()) {
		if (visible) {
			client->sendCreatureOutfit(creature, creature->getCurrentOutfit());
		} else {
			static Outfit_t outfit;
			client->sendCreatureOutfit(creature, outfit);
		}
	} else if (canSeeInvisibility()) {
		client->sendCreatureOutfit(creature, creature->getCurrentOutfit());
	} else {
		auto tile = creature->getTile();
		if (!tile) {
			return;
		}
		int32_t stackpos = tile->getClientIndexOfCreature(static_self_cast<Player>(), creature);
		if (stackpos == -1) {
			return;
		}

		if (visible) {
			if (stackpos >= 10) {
				sendUpdateTile(tile, creature->getPosition());
				return;
			}
			client->sendAddCreature(creature, creature->getPosition(), stackpos, false);
		} else {
			client->sendRemoveTileThing(creature->getPosition(), stackpos);
		}
	}
}

void Player::sendCreatureLight(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendCreatureLight(creature);
	}
}

void Player::sendCreatureIcon(const std::shared_ptr<Creature> &creature) const {
	if (client && !client->oldProtocol) {
		client->sendCreatureIcon(creature);
	}
}

bool Player::setRaceIconOverlay(uint16_t raceId, CreatureIconModifications_t icon, bool enabled) {
	if (raceId == 0 || icon == CreatureIconModifications_t::None || !magic_enum::enum_contains(icon)) {
		return false;
	}

	if (enabled) {
		return m_raceIconOverlays[raceId].insert(icon).second;
	}

	const auto raceIt = m_raceIconOverlays.find(raceId);
	if (raceIt == m_raceIconOverlays.end() || raceIt->second.erase(icon) == 0) {
		return false;
	}
	if (raceIt->second.empty()) {
		static_cast<void>(m_raceIconOverlays.erase(raceIt));
	}
	return true;
}

bool Player::clearRaceIconOverlays(CreatureIconModifications_t icon) {
	if (icon == CreatureIconModifications_t::None || !magic_enum::enum_contains(icon)) {
		return false;
	}

	bool changed = false;
	for (auto &[_, overlays] : m_raceIconOverlays) {
		changed = overlays.erase(icon) > 0 || changed;
	}
	static_cast<void>(std::erase_if(m_raceIconOverlays, [](const auto &entry) {
		return entry.second.empty();
	}));
	return changed;
}

std::vector<CreatureIcon> Player::getRaceIconOverlays(uint16_t raceId) const {
	std::vector<CreatureIcon> icons;
	const auto raceIt = m_raceIconOverlays.find(raceId);
	if (raceIt == m_raceIconOverlays.end()) {
		return icons;
	}

	icons.reserve(raceIt->second.size());
	for (const auto icon : raceIt->second) {
		icons.push_back(CreatureIcon { icon });
	}
	return icons;
}

void Player::refreshVisibleCreatureIcons() const {
	if (!client || client->oldProtocol) {
		return;
	}

	for (const auto &creature : Spectators().find<Creature>(getPosition(), false, MAP_MAX_CLIENT_VIEW_PORT_X, MAP_MAX_CLIENT_VIEW_PORT_X, MAP_MAX_CLIENT_VIEW_PORT_Y, MAP_MAX_CLIENT_VIEW_PORT_Y)) {
		sendCreatureIcon(creature);
	}
}

void Player::sendUpdateCreature(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendUpdateCreature(creature);
	}
}

void Player::sendCreatureWalkthrough(const std::shared_ptr<Creature> &creature, bool walkthrough) const {
	if (client) {
		client->sendCreatureWalkthrough(creature, walkthrough);
	}
}

void Player::sendCreatureShield(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->sendCreatureShield(creature);
	}
}

void Player::sendCreatureType(const std::shared_ptr<Creature> &creature, uint8_t creatureType) const {
	if (client) {
		client->sendCreatureType(creature, creatureType);
	}
}

void Player::sendSpellCooldown(uint16_t spellId, uint32_t time) const {
	if (client) {
		client->sendSpellCooldown(spellId, time);
	}
}

void Player::sendSpellGroupCooldown(SpellGroup_t groupId, uint32_t time) const {
	if (client) {
		client->sendSpellGroupCooldown(groupId, time);
	}
}

void Player::sendUseItemCooldown(uint32_t time) const {
	if (client) {
		client->sendUseItemCooldown(time);
	}
}

void Player::reloadCreature(const std::shared_ptr<Creature> &creature) const {
	if (client) {
		client->reloadCreature(creature);
	}
}

void Player::sendModalWindow(const ModalWindow &modalWindow) {
	if (!client) {
		return;
	}

	modalWindows.emplace_back(modalWindow.id);
	client->sendModalWindow(modalWindow);
}

// container

void Player::closeAllExternalContainers() {
	if (openContainers.empty()) {
		return;
	}

	std::vector<std::shared_ptr<Container>> containerToClose;
	for (const auto &[containerId, containerInfo] : openContainers) {
		const auto &container = containerInfo.container;
		if (!container) {
			continue;
		}

		if (container->getHoldingPlayer() != getPlayer()) {
			containerToClose.emplace_back(container);
		}
	}

	for (const auto &container : containerToClose) {
		autoCloseContainers(container);
	}
}

// container

void Player::sendAddContainerItem(const std::shared_ptr<Container> &container, std::shared_ptr<Item> item) {
	if (!client) {
		return;
	}

	if (!container) {
		return;
	}

	for (const auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container != container) {
			continue;
		}

		uint16_t slot = containerInfo.index;
		if (container->getID() == ITEM_BROWSEFIELD) {
			const uint16_t containerSize = container->size() - 1;
			const uint16_t pageEnd = containerInfo.index + container->capacity() - 1;
			if (containerSize > pageEnd) {
				slot = pageEnd;
				item = container->getItemByIndex(pageEnd);
			} else {
				slot = containerSize;
			}
		} else if (containerInfo.index >= container->capacity()) {
			item = container->getItemByIndex(containerInfo.index - 1);
		}
		client->sendAddContainerItem(containerId, slot, item);
	}
}

void Player::sendUpdateContainerItem(const std::shared_ptr<Container> &container, uint16_t slot, const std::shared_ptr<Item> &newItem) {
	if (!client) {
		return;
	}

	for (const auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container != container) {
			continue;
		}

		if (slot < containerInfo.index) {
			continue;
		}

		const uint16_t pageEnd = containerInfo.index + container->capacity();
		if (slot >= pageEnd) {
			continue;
		}

		client->sendUpdateContainerItem(containerId, slot, newItem);
	}
}

void Player::sendRemoveContainerItem(const std::shared_ptr<Container> &container, uint16_t slot) {
	if (!client) {
		return;
	}

	if (!container) {
		return;
	}

	for (auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container != container) {
			continue;
		}

		uint16_t &firstIndex = containerInfo.index;
		if (firstIndex > 0 && firstIndex >= container->size() - 1) {
			firstIndex -= container->capacity();
			sendContainer(containerId, container, false, firstIndex);
		}

		client->sendRemoveContainerItem(containerId, std::max<uint16_t>(slot, firstIndex), container->getItemByIndex(container->capacity() + firstIndex));
	}
}

void Player::sendContainer(uint8_t cid, const std::shared_ptr<Container> &container, bool hasParent, uint16_t firstIndex) const {
	if (client) {
		client->sendContainer(cid, container, hasParent, firstIndex);
	}
}

void Player::beginBatchUpdate() {
	++m_batching;
}

void Player::endBatchUpdate() {
	if (!m_batching) {
		return;
	}

	--m_batching;
	if (m_batching > 0) {
		return;
	}

	updateState();
	closeContainersOutOfRange();
}

void Player::sendBatchUpdateContainer(Container* container, bool hasParent) {
	if (!container || !client) {
		g_logger().warn("Player::sendBatchUpdateContainer - Invalid container or client for player {}.", getName());
		return;
	}

	if (!m_batching) {
		updateState();
		closeContainersOutOfRange();
	}

	for (auto &[cid, containerInfo] : openContainers) {
		if (containerInfo.container.get() != container) {
			continue;
		}

		auto &firstIndex = containerInfo.index;
		const uint32_t containerSize = containerInfo.container->size();
		if (firstIndex >= containerSize) {
			const uint32_t pageSize = std::max<uint32_t>(containerInfo.container->capacity(), 1);
			firstIndex = containerSize == 0 ? 0 : static_cast<uint16_t>(((containerSize - 1) / pageSize) * pageSize);
		}

		client->sendContainer(cid, containerInfo.container, hasParent, firstIndex);
		g_logger().debug("Player::sendBatchUpdateContainer - Sent batch update for container {} to player {}.", cid, getName());
	}
}

void Player::closeContainersOutOfRange() {
	if (!client) {
		return;
	}

	std::vector<uint8_t> containersToClose;
	for (const auto &[containerId, containerInfo] : openContainers) {
		const auto &container = containerInfo.container;
		if (!container) {
			continue;
		}

		if (shouldCloseContainer(container)) {
			checkLootContainers(container);
			containersToClose.emplace_back(containerId);
		}
	}

	for (const uint8_t containerId : containersToClose) {
		g_logger().debug("Player::closeContainersOutOfRange - Closing container {} for player {} due to out of range.", containerId, getName());
		closeContainer(containerId);
		client->sendCloseContainer(containerId);
	}
}

bool Player::shouldCloseContainer(const std::shared_ptr<Container> &container) const {
	if (!container || container->isRemoved()) {
		return true;
	}

	const auto topParent = container->getTopParent();
	if (!topParent) {
		return true;
	}

	if (topParent == getPlayer()) {
		return false;
	}

	if (const auto topItem = topParent->getItem()) {
		if (Position::areInRange<1, 1, 0>(getPosition(), topItem->getPosition())) {
			return false;
		}
	}

	if (const auto &depotChest = topParent->getDepotChest()) {
		for (const auto &[depotId, chest] : depotChests) {
			if (depotId != 0 && chest == depotChest) {
				return !isNearDepotBox();
			}
		}
	}

	return !Position::areInRange<1, 1, 0>(getPosition(), container->getPosition());
}

void Player::sendExivaRestrictions() {
	if (client) {
		client->sendExivaRestrictions();
	}
}

// Monk Update
void Player::sendMonkData(MonkData_t type, uint8_t value) {
	if (client) {
		client->sendMonkData(type, value);
	}
}

// inventory

void Player::sendDepotItems(const ItemsTierCountList &itemMap, uint16_t count) const {
	if (client) {
		client->sendDepotItems(itemMap, count);
	}
}

void Player::sendCloseDepotSearch() const {
	if (client) {
		client->sendCloseDepotSearch();
	}
}

void Player::sendDepotSearchResultDetail(uint16_t itemId, uint8_t tier, uint32_t depotCount, const ItemVector &depotItems, uint32_t inboxCount, const ItemVector &inboxItems, uint32_t stashCount) const {
	if (client) {
		client->sendDepotSearchResultDetail(itemId, tier, depotCount, depotItems, inboxCount, inboxItems, stashCount);
	}
}

void Player::sendCoinBalance() const {
	if (client) {
		client->sendCoinBalance();
	}
}

void Player::sendInventoryItem(Slots_t slot, const std::shared_ptr<Item> &item) const {
	if (client) {
		client->sendInventoryItem(slot, item);
	}
}

void Player::sendInventoryIds() const {
	if (client) {
		client->sendInventoryIds();
	}
}

std::vector<std::shared_ptr<Condition>> Player::getMuteConditions() const {
	std::vector<std::shared_ptr<Condition>> muteConditions;
	muteConditions.reserve(conditions.size());

	for (const auto &condition : conditions) {
		if (condition->getTicks() <= 0) {
			continue;
		}

		const auto &type = condition->getType();
		if (type != CONDITION_MUTED && type != CONDITION_CHANNELMUTEDTICKS && type != CONDITION_YELLTICKS) {
			continue;
		}

		muteConditions.emplace_back(condition);
	}
	return muteConditions;
}

[[nodiscard]] std::shared_ptr<Guild> Player::getGuild() const {
	return guild;
}

void Player::setGuild(const std::shared_ptr<Guild> &newGuild) {
	if (newGuild == guild) {
		return;
	}

	const auto oldGuild = guild;
	if (guild) {
		guild->removeMember(static_self_cast<Player>());
		guild = nullptr;
	}

	guildNick.clear();
	guildRank = nullptr;

	if (newGuild) {
		const auto &rank = newGuild->getRankByLevel(1);
		if (!rank) {
			if (oldGuild != guild) {
				ExpertPvp::refreshAllVisibleSituationMarks();
			}
			return;
		}

		guild = newGuild;
		guildRank = rank;
		newGuild->addMember(static_self_cast<Player>());
	}

	if (oldGuild != guild) {
		ExpertPvp::refreshAllVisibleSituationMarks();
	}
}

[[nodiscard]] GuildRank_ptr Player::getGuildRank() const {
	return guildRank;
}

void Player::setGuildRank(GuildRank_ptr newGuildRank) {
	guildRank = std::move(newGuildRank);
}

bool Player::isGuildMate(const std::shared_ptr<Player> &player) const {
	if (!player || !guild) {
		return false;
	}
	return guild == player->guild;
}

ReturnValue Player::addItemFromStash(uint16_t itemId, uint32_t itemCount) {
	const auto &itemType = Item::items[itemId];
	if (!itemType.id) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	double availableCapacity = getFreeCapacity();
	double itemWeight = itemType.weight;

	auto maxRetrievableByWeight = static_cast<uint32_t>(availableCapacity / itemWeight);
	uint32_t retrievableCount = std::min(maxRetrievableByWeight, itemCount);

	if (retrievableCount == 0) {
		sendMessageDialog("Not enough capacity. You could not retrieve any items.", ShowMessageDialogType::RetrieveError);
		return RETURNVALUE_NOTENOUGHROOM;
	}

	const auto &thisPtr = static_self_cast<Player>();
	std::vector<std::shared_ptr<Container>> containersCache;
	size_t cacheIndex = 0;
	bool fallbackConsumed = false;
	uint32_t freeStackSpace = 0;
	std::vector<std::shared_ptr<Item>> stackableItemsCache;
	const auto &mainBackpack = getBackpack();
	auto objectCategory = g_game().getObjectCategory(itemType);
	const auto &obtainContainer = g_game().findManagedContainer(thisPtr, fallbackConsumed, objectCategory, false);
	if (obtainContainer) {
		if (obtainContainer->capacity() > obtainContainer->size()) {
			containersCache.emplace_back(obtainContainer);
		}

		for (const auto &item : obtainContainer->getItems(true)) {
			const auto &subContainer = item->getContainer();
			if (subContainer && subContainer->capacity() > subContainer->size()) {
				containersCache.emplace_back(subContainer);
			}

			if (item && item->getID() == itemId && item->isStackable()) {
				uint32_t availableSpace = item->getStackSize() - item->getItemCount();
				if (availableSpace > 0) {
					stackableItemsCache.emplace_back(item);
					freeStackSpace += availableSpace;
				}
			}
		}
	} else {
		containersCache = getAllContainers();
	}

	uint32_t maxBySlots = 0;
	if (itemType.stackable) {
		uint32_t freeSlots = getFreeBackpackSlots();
		maxBySlots = freeStackSpace + (freeSlots * itemType.stackSize);
	} else {
		maxBySlots = getFreeBackpackSlots();
	}

	uint32_t finalRetrievable = std::min({ maxBySlots, retrievableCount });

	// Check if there is enough space to add the items
	bool canAddItems = false;
	if (itemType.stackable) {
		// For stackable items, check space in existing stacks and free slots
		uint32_t totalSpace = freeStackSpace;
		for (const auto &container : containersCache) {
			uint32_t freeContainerSlots = container->capacity() - container->size();
			totalSpace += freeContainerSlots * itemType.stackSize;
		}
		canAddItems = totalSpace >= finalRetrievable;
	} else {
		// For non-stackable items, check free slots
		uint32_t totalFreeSlots = 0;
		for (const auto &container : containersCache) {
			totalFreeSlots += container->capacity() - container->size();
		}
		canAddItems = totalFreeSlots >= finalRetrievable;
	}

	if (!canAddItems) {
		sendMessageDialog("Not enough space. You could not retrieve any items.", ShowMessageDialogType::RetrieveError);
		return RETURNVALUE_NOTENOUGHROOM;
	}

	// Remove the item from the stash if have enough space
	if (!withdrawItem(itemId, finalRetrievable)) {
		g_logger().warn("Failed to remove itemId: {} from stash, to player: {}, requested: {}", itemId, getName(), finalRetrievable);
		return RETURNVALUE_NOTPOSSIBLE;
	}

	uint32_t addedItemCount = 0;
	uint32_t remainingToRetrieve = finalRetrievable;
	BatchUpdate batchUpdate(getPlayer());
	batchUpdate.addContainers(containersCache);

	if (itemType.stackable) {
		while (remainingToRetrieve > 0 && availableCapacity >= itemWeight) {
			uint32_t addValue = std::min<uint32_t>(itemType.stackSize, remainingToRetrieve);
			remainingToRetrieve -= addValue;

			bool itemAdded = false;

			for (auto it = stackableItemsCache.begin(); it != stackableItemsCache.end();) {
				auto &stackableItem = *it;
				if (addValue == 0) {
					break;
				}

				uint32_t spaceInStack = stackableItem->getStackSize() - stackableItem->getItemCount();
				uint32_t stackableCount = std::min(spaceInStack, addValue);

				if (stackableCount > 0) {
					stackableItem->getParent()->updateThing(
						stackableItem, stackableItem->getID(),
						stackableItem->getItemCount() + stackableCount
					);
					addValue -= stackableCount;
					addedItemCount += stackableCount;
					itemAdded = true;
					availableCapacity -= stackableCount * itemWeight;

					if (stackableItem->getItemCount() >= stackableItem->getStackSize()) {
						it = stackableItemsCache.erase(it);
						continue;
					}
				}
				++it;
			}

			while (addValue > 0 && cacheIndex < containersCache.size()) {
				const auto &targetContainer = containersCache[cacheIndex];
				if (!targetContainer) {
					++cacheIndex;
					continue;
				}

				if (targetContainer->capacity() > targetContainer->size()) {
					uint32_t toCreate = std::min<uint32_t>(addValue, itemType.stackSize);
					if (availableCapacity < toCreate * itemWeight) {
						break;
					}

					const auto &newItem = Item::createItemBatch(itemId, toCreate, 0);
					if (!newItem) {
						g_logger().warn("[addItemFromStash] Failed to create new stackable itemId: {} for player {}", itemId, getName());
						break;
					}

					targetContainer->addThing(newItem);
					if (!isBatching()) {
						onSendContainer(targetContainer);
					}
					addedItemCount += toCreate;
					availableCapacity -= toCreate * itemWeight;
					addValue -= toCreate;
					itemAdded = true;
				}

				if (targetContainer->capacity() <= targetContainer->size()) {
					++cacheIndex;
				}
			}

			if (!itemAdded && addValue > 0) {
				g_logger().warn("No more space available for itemId: {}, remaining: {}", itemId, addValue);
				break;
			}
		}
	}

	if (!itemType.stackable) {
		while (finalRetrievable > 0 && cacheIndex < containersCache.size()) {
			auto &targetContainer = containersCache[cacheIndex];
			if (!targetContainer) {
				++cacheIndex;
				continue;
			}

			if (targetContainer->capacity() > targetContainer->size()) {
				const auto &newItem = Item::createItemBatch(itemId, 1, 0);
				if (!newItem) {
					g_logger().warn("[addItemFromStash] Failed to create new itemId: {} for player {}", itemId, getName());
					break;
				}

				targetContainer->addThing(newItem);
				if (!isBatching()) {
					onSendContainer(targetContainer);
				}
				addedItemCount += 1;
				finalRetrievable -= 1;
			}

			if (targetContainer->capacity() <= targetContainer->size()) {
				++cacheIndex;
			}
		}
	}

	std::string itemName = itemType.name + (addedItemCount > 1 ? "s" : "");
	sendTextMessage(MESSAGE_STATUS, fmt::format("Retrieved {}x {}.", addedItemCount, itemName));

	if (!isDepotSearchOpenOnItem(itemId)) {
		sendOpenStash();
	}

	if (addedItemCount > 0) {
		updateState();
	}

	availableCapacity = getFreeCapacity();
	bool limitedByCapacity = (addedItemCount < itemCount) && (availableCapacity < itemWeight);
	bool limitedBySlots = (addedItemCount < retrievableCount) && !limitedByCapacity;

	if (limitedByCapacity) {
		sendMessageDialog("Not enough capacity. You could not retrieve all items.", ShowMessageDialogType::RetrieveError);
	} else if (limitedBySlots) {
		sendMessageDialog("Not enough space. You could not retrieve all items.", ShowMessageDialogType::RetrieveError);
	}

	return addedItemCount > 0 ? RETURNVALUE_NOERROR : RETURNVALUE_NOTENOUGHROOM;
}

std::vector<std::shared_ptr<Container>> Player::getAllContainers(bool onlyFromMainBackpack) const {
	std::vector<std::shared_ptr<Container>> containersCache;

	// Add main backpack to the cache
	if (onlyFromMainBackpack) {
		const auto &mainBp = getBackpack();
		if (mainBp) {
			containersCache.emplace_back(mainBp);
		}
	}

	// Gather all containers from player inventory
	for (uint32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_AMMO; ++slot) {
		// Skip slots check if onlyFromMainBackpack is true
		if (onlyFromMainBackpack) {
			break;
		}

		const auto &slotItem = getInventoryItem(static_cast<Slots_t>(slot));
		if (!slotItem) {
			continue;
		}

		if (auto container = slotItem->getContainer()) {
			containersCache.emplace_back(container);
		}
	}

	// Add all nested containers to the cache
	for (size_t i = 0; i < containersCache.size(); i++) {
		const auto &container = containersCache[i];
		if (!container) {
			continue;
		}

		for (const auto &item : container->getItemList()) {
			if (auto subContainer = item->getContainer()) {
				containersCache.emplace_back(subContainer);
			}
		}
	}

	return containersCache;
}

std::shared_ptr<Container> Player::getBackpack() const {
	const auto &item = getInventoryItem(CONST_SLOT_BACKPACK);
	if (!item) {
		return nullptr;
	}

	const auto &container = item->getContainer();
	return container;
}

ReturnValue Player::addItemBatchToPaginedContainer(
	const std::shared_ptr<Container> &container,
	uint16_t itemId,
	uint32_t totalCount,
	uint32_t &actuallyAdded,
	uint32_t flags /*= 0*/,
	uint8_t tier /*= 0*/,
	bool testOnly /*= false*/
) {
	actuallyAdded = 0;

	if (!container) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	if (totalCount == 0) {
		return RETURNVALUE_NOERROR;
	}

	const auto &itemType = Item::items[itemId];
	if (!itemType.id) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	uint32_t maxStackSize = itemType.stackable && itemType.stackSize > 0 ? itemType.stackSize : 1;
	std::shared_ptr<Item> mergeProbeItem;
	if (itemType.stackable) {
		mergeProbeItem = Item::createItemBatch(itemId, 1, 0);
		if (!mergeProbeItem) {
			return RETURNVALUE_NOTPOSSIBLE;
		}

		if (tier > 0) {
			mergeProbeItem->setTier(tier);
		}
	}

	const auto canMergeWithExistingStack = [&](const std::shared_ptr<Item> &existingItem) {
		return existingItem
			&& mergeProbeItem
			&& existingItem->isStackable()
			&& existingItem->equals(mergeProbeItem)
			&& existingItem->getItemCount() < existingItem->getStackSize();
	};

	struct StackMergeSnapshot {
		std::shared_ptr<Item> item;
		std::shared_ptr<Cylinder> parent;
		uint32_t count = 0;
	};

	std::vector<StackMergeSnapshot> stackMergeSnapshots;
	std::vector<std::shared_ptr<Item>> addedItems;

	auto rollbackBatchChanges = [&]() {
		for (auto it = addedItems.rbegin(); it != addedItems.rend(); ++it) {
			const auto &addedItem = *it;
			if (!addedItem || !addedItem->getParent()) {
				continue;
			}

			const ReturnValue removeResult = removeItem(addedItem, addedItem->getItemCount());
			if (removeResult != RETURNVALUE_NOERROR) {
				g_logger().error("{} - Failed to rollback added item {} amount {} for player {}, error code: {}", __FUNCTION__, addedItem->getID(), addedItem->getItemCount(), getName(), getReturnMessage(removeResult));
			}
		}

		for (auto it = stackMergeSnapshots.rbegin(); it != stackMergeSnapshots.rend(); ++it) {
			if (!it->item || !it->parent) {
				continue;
			}

			it->parent->updateThing(it->item, it->item->getID(), it->count);
		}

		actuallyAdded = 0;
	};

	const auto failAfterBatchMutation = [&](ReturnValue returnValue) {
		if (!testOnly) {
			rollbackBatchChanges();
		}
		return returnValue;
	};

	bool hasReservedCapacity = false;
	uint64_t remainingItemCapacity = 0;
	ReturnValue capacityError = RETURNVALUE_CONTAINERISFULL;

	if (const auto &inboxContainer = std::dynamic_pointer_cast<Inbox>(container)) {
		hasReservedCapacity = true;
		remainingItemCapacity = inboxContainer->getRemainingItemCapacity();
		capacityError = RETURNVALUE_DEPOTISFULL;
	} else if (container->hasPagination()) {
		hasReservedCapacity = true;
		const uint64_t currentItems = container->getItemHoldingCount();
		const uint64_t maxItems = container->getMaxCapacity();
		remainingItemCapacity = currentItems >= maxItems ? 0 : maxItems - currentItems;
	}

	if (hasReservedCapacity) {
		uint64_t mergeableCount = 0;
		for (const auto &existingItem : container->getItemList()) {
			if (!canMergeWithExistingStack(existingItem)) {
				continue;
			}

			mergeableCount += existingItem->getStackSize() - existingItem->getItemCount();
			if (mergeableCount >= totalCount) {
				break;
			}
		}

		const uint64_t remainingAfterMerge = totalCount > mergeableCount ? static_cast<uint64_t>(totalCount) - mergeableCount : 0;
		const uint64_t chunksNeeded = (remainingAfterMerge + maxStackSize - 1) / maxStackSize;
		if (chunksNeeded > remainingItemCapacity) {
			return capacityError;
		}
	}

	std::unique_ptr<BatchUpdate> batchUpdate;
	if (!testOnly && client) {
		batchUpdate = std::make_unique<BatchUpdate>(getPlayer());
		batchUpdate->add(container);
	}

	uint32_t remaining = totalCount;
	if (itemType.stackable) {
		for (const auto &existingItem : container->getItemList()) {
			if (remaining == 0) {
				break;
			}

			if (!canMergeWithExistingStack(existingItem)) {
				continue;
			}

			uint32_t spaceInStack = existingItem->getStackSize() - existingItem->getItemCount();
			uint32_t toMerge = std::min(remaining, spaceInStack);
			if (toMerge == 0) {
				continue;
			}

			if (!testOnly) {
				const auto &parent = existingItem->getParent();
				if (!parent) {
					return failAfterBatchMutation(RETURNVALUE_NOTPOSSIBLE);
				}

				const uint32_t previousCount = existingItem->getItemCount();
				stackMergeSnapshots.push_back({ existingItem, parent, previousCount });
				parent->updateThing(existingItem, existingItem->getID(), existingItem->getItemCount() + toMerge);
				if (existingItem->getItemCount() != previousCount + toMerge) {
					return failAfterBatchMutation(RETURNVALUE_NOTPOSSIBLE);
				}
				actuallyAdded += toMerge;
			}

			remaining -= toMerge;
		}
	}

	while (remaining > 0) {
		uint32_t toStack = std::min(remaining, maxStackSize);

		std::shared_ptr<Item> newItem = Item::createItemBatch(itemId, toStack, 0);
		if (!newItem) {
			return failAfterBatchMutation(RETURNVALUE_NOTPOSSIBLE);
		}

		auto charges = newItem->getCharges();
		if (charges > 0) {
			toStack = std::min<uint32_t>(toStack, charges);
		}

		if (tier > 0) {
			newItem->setTier(tier);
		}

		ReturnValue rv = container->queryAdd(INDEX_WHEREEVER, newItem, toStack, flags);
		if (rv != RETURNVALUE_NOERROR) {
			return failAfterBatchMutation(rv);
		}

		if (!testOnly) {
			container->addThing(newItem);
			if (newItem->getParent() != container) {
				return failAfterBatchMutation(RETURNVALUE_NOTPOSSIBLE);
			}

			addedItems.emplace_back(newItem);
			actuallyAdded += toStack;
		}
		remaining -= toStack;
	}

	if (testOnly) {
		return RETURNVALUE_NOERROR;
	}

	if (actuallyAdded != totalCount) {
		return failAfterBatchMutation(RETURNVALUE_NOTPOSSIBLE);
	}

	return RETURNVALUE_NOERROR;
}

ReturnValue Player::addItemBatch(
	uint16_t itemId,
	uint32_t totalCount,
	uint32_t &actuallyAdded,
	const AddItemBatchOptions &options /*= {}*/
) {
	struct AddItemBatchState {
		uint32_t totalCount;
		uint32_t remaining;
		uint32_t &actuallyAdded;
		ReturnValue returnError = RETURNVALUE_NOERROR;
	};

	actuallyAdded = 0;
	if (totalCount == 0) {
		return RETURNVALUE_NOERROR;
	}

	const auto &itemType = Item::items[itemId];
	if (!itemType.id) {
		return RETURNVALUE_NOTPOSSIBLE;
	}

	uint32_t flags = options.flags;
	const bool dropOnMap = options.dropOnMap || ((flags & FLAG_DROPONMAP) != 0);

	if (!itemType.movable && !itemType.pickupable) {
		const auto &tile = getTile();
		if (!tile) {
			return RETURNVALUE_NOTPOSSIBLE;
		}

		const auto &newItem = Item::createItemBatch(itemId, totalCount, 0, true);
		if (!newItem) {
			g_logger().error("[Player::addItemBatch] Failed to create non-movable item {} for player {}", itemId, getName());
			return RETURNVALUE_NOTPOSSIBLE;
		}

		auto queryAdd = tile->queryAdd(0, newItem, totalCount, flags);
		if (queryAdd != RETURNVALUE_NOERROR) {
			g_logger().warn("[Player::addItemBatch] Could not add item {} to tile for player {}", itemId, getName());
			return queryAdd;
		}

		tile->addThing(newItem);
		actuallyAdded = totalCount;
		return RETURNVALUE_NOERROR;
	}

	const auto &thisPlayer = getPlayer();
	BatchUpdate batchUpdate(thisPlayer);

	std::vector<std::shared_ptr<Container>> containersCache;
	// If the item is a shopping bag, we need to find the correct container to add the items to obtain container
	bool fallbackConsumed = false;
	auto objectCategory = g_game().getObjectCategory(itemType);
	const auto &obtainContainer = g_game().findManagedContainer(thisPlayer, fallbackConsumed, objectCategory, false);
	if (options.backpackId == ITEM_SHOPPING_BAG && obtainContainer) {
		if (obtainContainer->capacity() > obtainContainer->size()) {
			containersCache.push_back(obtainContainer);
		}

		for (const auto &item : obtainContainer->getItems(true)) {
			const auto &subContainer = item->getContainer();
			if (subContainer && subContainer->capacity() > subContainer->size()) {
				containersCache.push_back(subContainer);
			}
		}
	} else {
		containersCache = getAllContainers(!itemType.isAmmo());
	}

	auto collectStackableItems = [&](const std::vector<std::shared_ptr<Container>> &containers) {
		std::vector<std::shared_ptr<Item>> stackableItemsCache;
		stackableItemsCache.reserve(128);
		// Container-held items
		for (const auto &container : containers) {
			for (const auto &item : container->getItemList()) {
				if (item->getID() == itemId && item->isStackable() && item->getItemCount() < item->getStackSize()) {
					stackableItemsCache.push_back(item);
				}
			}
		}
		// Inventory slot items
		for (int slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_LAST; ++slot) {
			const auto &invItem = getInventoryItem(static_cast<Slots_t>(slot));
			if (invItem && invItem->getID() == itemId && invItem->isStackable() && invItem->getItemCount() < invItem->getStackSize()) {
				stackableItemsCache.push_back(invItem);
			}
		}
		return stackableItemsCache;
	};

	auto stackableItemsCache = collectStackableItems(containersCache);

	uint32_t remaining = totalCount;
	const uint32_t maxStackSize = itemType.stackable ? itemType.stackSize : 1;
	const bool hasFreeSlots = std::ranges::any_of(inventory, [](const auto &it) { return !it; }) || std::ranges::any_of(containersCache, [](const auto &c) { return c && c->capacity() > c->size(); });

	AddItemBatchState state { totalCount, remaining, actuallyAdded };

	auto checkOverflow = [&](const char* errorCode, bool setError) {
		if (state.actuallyAdded <= state.totalCount) {
			return false;
		}

		g_logger().error("[Error code: {}] player: {}, overflow detected: actuallyAdded ({}) > totalCount ({})", errorCode, getName(), state.actuallyAdded, state.totalCount);
		if (setError) {
			state.returnError = RETURNVALUE_NOTPOSSIBLE;
		}
		return true;
	};

	auto stackExistingItems = [&](std::vector<std::shared_ptr<Item>> &items) {
		for (size_t i = 0; i < items.size() && state.remaining > 0; i++) {
			auto &existingItem = items[i];

			uint32_t spaceLeft = existingItem->getStackSize() - existingItem->getItemCount();
			uint32_t toStack = std::min(spaceLeft, state.remaining);

			const auto &itemParent = existingItem->getParent();
			const auto &itemParentContainer = itemParent ? itemParent->getContainer() : nullptr;
			if (itemParentContainer) {
				batchUpdate.add(itemParentContainer);
				itemParentContainer->updateThing(
					existingItem,
					existingItem->getID(),
					existingItem->getItemCount() + toStack
				);
			} else {
				// Inventory slot item: atualiza diretamente
				existingItem->setItemCount(existingItem->getItemCount() + toStack);
			}

			state.actuallyAdded += toStack;
			state.remaining -= toStack;

			if (existingItem->getItemCount() >= existingItem->getStackSize()) {
				items[i] = items.back();
				items.pop_back();
				i--;
			}

			if (checkOverflow("01", true)) {
				return false;
			}
		}
		return true;
	};

	auto addItemsToEmptySlots = [&]() {
		for (uint32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_AMMO && state.remaining > 0; ++slot) {
			auto slotType = static_cast<Slots_t>(slot);
			const auto &item = getInventoryItem(slotType);
			if (item) {
				continue;
			}

			uint32_t toStack = std::min(state.remaining, maxStackSize);
			if (toStack == 0) {
				continue;
			}

			const auto &newItem = Item::createItemBatch(itemId, toStack, options.subType);

			ReturnValue ret = queryAdd(slot, newItem, toStack, flags);
			if (ret != RETURNVALUE_NOERROR) {
				continue;
			}

			if (options.tier > 0) {
				newItem->setTier(options.tier);
			}

			auto charges = newItem->getCharges();
			if (charges > 0) {
				toStack = std::min<uint32_t>(toStack, charges);
			}

			Slots_t updateSlot = slotType;
			const auto &mainBackpack = getInventoryItem(CONST_SLOT_BACKPACK);
			if (options.backpackId == ITEM_SHOPPING_BAG && !mainBackpack && options.inBackpacks && queryAdd(CONST_SLOT_BACKPACK, newItem, toStack, flags) == RETURNVALUE_NOERROR) {
				addThing(CONST_SLOT_BACKPACK, newItem);
				updateSlot = CONST_SLOT_BACKPACK;
			} else {
				addThing(slot, newItem);
			}

			const auto equipResult = g_moveEvents().onPlayerEquip(thisPlayer, newItem, updateSlot, false);
			if (equipResult == 0) {
				state.returnError = RETURNVALUE_NOTPOSSIBLE;
				return false;
			}

			state.actuallyAdded += toStack;
			state.remaining -= toStack;

			if (checkOverflow("02", false)) {
				return false;
			}
		}

		return true;
	};

	auto addItemsToContainers = [&]() {
		size_t containerIndex = 0;
		while (!containersCache.empty() && state.remaining > 0) {
			if (containerIndex >= containersCache.size()) {
				break;
			}

			auto &container = containersCache[containerIndex];
			if (container->capacity() <= container->size()) {
				containerIndex++;
				continue;
			}

			uint32_t toStack = std::min(state.remaining, maxStackSize);
			if (!itemType.stackable || itemType.isWrappable()) {
				toStack = 1;
			}
			const auto &newItem = Item::createItemBatch(itemId, toStack, options.subType, true);
			if (options.tier > 0) {
				newItem->setTier(options.tier);
			}

			auto charges = newItem->getCharges();
			if (charges > 0) {
				toStack = std::min<uint32_t>(toStack, charges);
			}

			auto queryAddResult = container->queryAdd(INDEX_WHEREEVER, newItem, toStack, flags);
			if (queryAddResult != RETURNVALUE_NOERROR) {
				g_logger().warn("[Player::addItemBatch] Failed to add item: {} to container for player: {}, error code: {}", itemId, getName(), getReturnMessage(queryAddResult));
				state.returnError = queryAddResult;
				return false;
			}

			batchUpdate.add(container);
			container->addThing(newItem);
			state.actuallyAdded += toStack;
			state.remaining -= toStack;

			if (checkOverflow("03", false)) {
				return false;
			}
		}
		return true;
	};

	auto addItemsToBackpacks = [&]() {
		std::shared_ptr<Container> currentBackpack = nullptr;
		while (state.remaining > 0) {
			if (!currentBackpack || currentBackpack->size() >= currentBackpack->capacity()) {
				currentBackpack = Container::create(options.backpackId);
				if (!currentBackpack) {
					g_logger().error("[Player::addItemBatch] Failed to create backpack for player {}", getName());
					return false;
				}

				bool addedBackpack = false;
				for (uint32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_AMMO; ++slot) {
					auto slotType = static_cast<Slots_t>(slot);
					const auto &inventoryItem = getInventoryItem(slotType);
					if (!inventoryItem && queryAdd(slot, currentBackpack, 1, flags) == RETURNVALUE_NOERROR) {
						addThing(slot, currentBackpack);
						addedBackpack = true;
						break;
					}
				}

				if (!addedBackpack) {
					for (auto &container : containersCache) {
						addedBackpack = container->capacity() > container->size()
							&& container->queryAdd(
								   INDEX_WHEREEVER,
								   currentBackpack,
								   currentBackpack->getItemHoldingCount(),
								   FLAG_IGNORENOTMOVABLE
							   ) == RETURNVALUE_NOERROR;
						if (addedBackpack) {
							batchUpdate.add(container);
							container->addThing(currentBackpack);
							containersCache.push_back(currentBackpack);
							break;
						}
					}
				}

				if (!addedBackpack) {
					return false;
				}
			}

			uint32_t itemsToAdd = std::min(state.remaining, maxStackSize);
			if (!itemType.stackable || itemType.isWrappable()) {
				itemsToAdd = 1;
			}
			const auto &newItem = Item::createItemBatch(itemId, itemsToAdd, options.subType, true);
			if (!newItem) {
				g_logger().warn("[Player::addItemBatch] Failed to create item for player {}", getName());
				return false;
			}

			if (options.tier > 0) {
				newItem->setTier(options.tier);
			}

			auto returnQueryAdd = currentBackpack->queryAdd(INDEX_WHEREEVER, newItem, 1, flags);
			if (returnQueryAdd != RETURNVALUE_NOERROR) {
				g_logger().warn("[Player::addItemBatch] Failed to add item to backpack for player: {}, error code: {}", getName(), getReturnMessage(returnQueryAdd));
				state.returnError = returnQueryAdd;
				return false;
			}

			batchUpdate.add(currentBackpack);
			currentBackpack->addItem(newItem);
			state.remaining -= itemsToAdd;
			state.actuallyAdded += itemsToAdd;

			if (checkOverflow("06", false)) {
				return false;
			}
		}

		return true;
	};

	auto addItemsToTile = [&]() {
		const auto &tile = getTile();
		while (state.remaining > 0) {
			uint32_t toStack = std::min(state.remaining, maxStackSize);
			const auto &newItem = Item::createItemBatch(itemId, toStack, options.subType, true);
			if (!tile) {
				break;
			}

			auto queryAddResult = tile->queryAdd(0, newItem, toStack, flags);
			if (queryAddResult != RETURNVALUE_NOERROR) {
				g_logger().warn("[Player::addItemBatch] Failed to add item: {} to tile for player: {}, error code: {}", itemId, getName(), getReturnMessage(queryAddResult));
				state.returnError = queryAddResult;
				break;
			}

			if (options.tier > 0) {
				newItem->setTier(options.tier);
			}
			auto charges = newItem->getCharges();
			if (charges > 0) {
				toStack = std::min<uint32_t>(toStack, charges);
			}

			tile->addThing(newItem);
			state.actuallyAdded += toStack;
			state.remaining -= toStack;

			if (checkOverflow("07", false)) {
				break;
			}
		}
	};

	// Stack existing items only if no free slots are available or `inBackpacks` is false
	if (!hasFreeSlots || !options.inBackpacks) {
		if (!stackExistingItems(stackableItemsCache)) {
			return state.returnError != RETURNVALUE_NOERROR ? state.returnError : RETURNVALUE_NOTPOSSIBLE;
		}
	}

	if (!addItemsToEmptySlots()) {
		return state.returnError != RETURNVALUE_NOERROR ? state.returnError : RETURNVALUE_NOTPOSSIBLE;
	}

	if (!options.inBackpacks && !addItemsToContainers()) {
		return state.returnError != RETURNVALUE_NOERROR ? state.returnError : RETURNVALUE_NOTPOSSIBLE;
	}

	if (options.inBackpacks && !addItemsToBackpacks()) {
		return state.returnError != RETURNVALUE_NOERROR ? state.returnError : RETURNVALUE_NOTPOSSIBLE;
	}

	if (state.remaining > 0 && dropOnMap) {
		addItemsToTile();
	}

	if (state.remaining > 0) {
		g_logger().debug("[Player::addItemBatch] Player: {} missing slots for: {} items from item: {}", getName(), state.remaining, itemType.name);
	}

	updateState();

	if (state.actuallyAdded > 0) {
		return RETURNVALUE_NOERROR;
	}

	if (state.returnError != RETURNVALUE_NOERROR) {
		return state.returnError;
	}

	return RETURNVALUE_NOTENOUGHROOM;
}

ReturnValue Player::removeItem(const std::shared_ptr<Item> &item, uint32_t count /*= 0*/) {
	if (!item) {
		g_logger().debug("{} - Item is nullptr", __FUNCTION__);
		return RETURNVALUE_NOTPOSSIBLE;
	}

	const auto &cylinder = item->getParent();
	if (!cylinder) {
		g_logger().debug("{} - Cylinder is nullptr", __FUNCTION__);
		return RETURNVALUE_NOTPOSSIBLE;
	}

	if (count == 0 || count > item->getItemCount()) {
		count = item->getItemCount();
	}

	ReturnValue ret = cylinder->queryRemove(item, count, FLAG_IGNORENOTMOVABLE);
	if (ret != RETURNVALUE_NOERROR) {
		g_logger().debug("{} - Failed to execute query remove", __FUNCTION__);
		return ret;
	}

	cylinder->removeThing(item, count);

	if (item->isRemoved()) {
		item->onRemoved();
		item->stopDecaying();
	}

	return RETURNVALUE_NOERROR;
}

uint32_t sendStowItems(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &stowItem, StashContainerList &itemDict, uint32_t totalItemsToStow, uint32_t maxItemsToStow) {
	uint32_t itemsAdded = 0;

	if (stowItem->getID() == item->getID()) {
		uint32_t stowableToAdd = std::min<uint32_t>(stowItem->getItemAmount(), maxItemsToStow - totalItemsToStow);
		itemDict.emplace_back(stowItem, stowableToAdd);
		itemsAdded += stowableToAdd;
	}

	if (const auto &container = stowItem->getContainer()) {
		for (const auto &[stowableItem, stowableCount] : container->getStowableItems()) {
			if (totalItemsToStow + itemsAdded >= maxItemsToStow) {
				break;
			}

			if (stowableItem->getID() != item->getID()) {
				continue;
			}

			uint32_t stowableToAdd = std::min(stowableCount, maxItemsToStow - (totalItemsToStow + itemsAdded));
			itemDict.emplace_back(stowableItem, stowableToAdd);
			itemsAdded += stowableToAdd;
		}
	}

	return itemsAdded;
}

void Player::stowItem(const std::shared_ptr<Item> &item, uint32_t count, bool allItems) {
	if (!item || (!item->isItemStorable() && item->getID() != ITEM_GOLD_POUCH)) {
		sendCancelMessage("This item cannot be stowed here.");
		return;
	}

	if (!item->isItemStorable() && item->getID() != ITEM_GOLD_POUCH) {
		if (!item->getParent()) {
			sendCancelMessage("This item cannot be stowed here.");
			return;
		}
		if (!item->getParent()->getItem()) {
			sendCancelMessage("This item cannot be stowed here.");
			return;
		}
		if (item->getParent()->getItem()->getID() != ITEM_GOLD_POUCH) {
			sendCancelMessage("This item cannot be stowed here.");
			return;
		}
	}

	StashContainerList itemDict;
	uint32_t totalItemsToStow = 0;
	uint32_t maxItemsToStow = g_configManager().getNumber(STASH_MANAGE_AMOUNT);

	if (allItems) {
		if (item->getContainer()) {
			sendCancelMessage("You cannot stow containers.");
			return;
		}

		const bool itemIsInsideDepot = item->isInsideDepot(true);
		if (!itemIsInsideDepot) {
			// Stow items from player backpack
			if (const auto &backpack = getBackpack()) {
				totalItemsToStow += sendStowItems(item, backpack, itemDict, totalItemsToStow, maxItemsToStow);
			}

			// Stow items from loot pouch
			if (const auto &itemParent = item->getParent()) {
				if (const auto &lootPouch = itemParent->getItem(); lootPouch && lootPouch->getID() == ITEM_GOLD_POUCH) {
					totalItemsToStow += sendStowItems(item, lootPouch, itemDict, totalItemsToStow, maxItemsToStow);
				}
			}
		}

		// Stow items from depot locker
		if (const auto &depotLocker = getActiveDepotLocker(); depotLocker && itemIsInsideDepot) {
			const auto &[itemVector, itemMap] = requestLockerItems(depotLocker);
			for (const auto &lockerItem : itemVector) {
				totalItemsToStow += lockerItem ? sendStowItems(item, lockerItem, itemDict, totalItemsToStow, maxItemsToStow) : 0;
			}
		}
	} else if (const auto &container = item->getContainer()) {
		for (const auto &[stowableItem, stowableCount] : container->getStowableItems()) {
			if (totalItemsToStow >= maxItemsToStow) {
				break;
			}

			uint32_t stowableToAdd = std::min(stowableCount, maxItemsToStow - totalItemsToStow);
			itemDict.emplace_back(stowableItem, stowableToAdd);
			totalItemsToStow += stowableToAdd;
		}
	} else {
		uint32_t stowableToAdd = std::min(count, maxItemsToStow - totalItemsToStow);
		itemDict.emplace_back(item, stowableToAdd);
		totalItemsToStow += stowableToAdd;
	}

	if (itemDict.empty()) {
		sendCancelMessage("There are no stowable items in this container.");
		return;
	}

	if (totalItemsToStow >= maxItemsToStow) {
		sendTextMessage(MESSAGE_EVENT_ADVANCE, fmt::format("You have reached the maximum stow limit of {} items. Try to stow again.", maxItemsToStow));
	}

	stashContainer(itemDict);
}

void Player::sendPreyData() const {
	if (client) {
		for (const std::unique_ptr<PreySlot> &slot : preys) {
			client->sendPreyData(slot);
		}

		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards());
	}
}

void Player::sendPreyTimeLeft(const std::unique_ptr<PreySlot> &slot) const {
	if (g_configManager().getBoolean(PREY_ENABLED) && client) {
		client->sendPreyTimeLeft(slot);
	}
}

void Player::reloadPreySlot(PreySlot_t slotid) {
	if (g_configManager().getBoolean(PREY_ENABLED) && client) {
		client->sendPreyData(getPreySlotById(slotid));
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
}

const std::unique_ptr<PreySlot> &Player::getPreySlotById(PreySlot_t slotid) {
	if (auto it = std::ranges::find_if(preys, [slotid](const std::unique_ptr<PreySlot> &preyIt) {
			return preyIt->id == slotid;
		});
	    it != preys.end()) {
		return *it;
	}

	return PreySlotNull;
}

bool Player::setPreySlotClass(std::unique_ptr<PreySlot> &slot) {
	if (getPreySlotById(slot->id)) {
		return false;
	}

	preys.emplace_back(std::move(slot));
	return true;
}

bool Player::usePreyCards(uint16_t amount) {
	if (preyCards < amount) {
		return false;
	}

	preyCards -= amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
	return true;
}

void Player::addPreyCards(uint64_t amount) {
	preyCards += amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
}

uint64_t Player::getPreyCards() const {
	return preyCards;
}

uint32_t Player::getPreyRerollPrice() const {
	return getLevel() * g_configManager().getNumber(PREY_REROLL_PRICE_LEVEL);
}

std::vector<uint16_t> Player::getPreyBlackList() const {
	std::vector<uint16_t> rt;
	for (const std::unique_ptr<PreySlot> &slot : preys) {
		if (slot) {
			if (slot->isOccupied()) {
				rt.push_back(slot->selectedRaceId);
			}
			for (uint16_t raceId : slot->raceIdList) {
				rt.push_back(raceId);
			}
		}
	}

	return rt;
}

const std::unique_ptr<PreySlot> &Player::getPreyWithMonster(uint16_t raceId) const {
	if (!g_configManager().getBoolean(PREY_ENABLED)) {
		return PreySlotNull;
	}

	if (auto it = std::ranges::find_if(preys, [raceId](const std::unique_ptr<PreySlot> &preyPtr) {
			return preyPtr->selectedRaceId == raceId;
		});
	    it != preys.end()) {
		return *it;
	}

	return PreySlotNull;
}

// Task hunting system

void Player::initializeTaskHunting() {
	if (taskHunting.empty()) {
		for (uint8_t slotId = PreySlot_First; slotId <= PreySlot_Last; slotId++) {
			auto slot = std::make_unique<TaskHuntingSlot>(static_cast<PreySlot_t>(slotId));
			if (!g_configManager().getBoolean(TASK_HUNTING_ENABLED)) {
				slot->state = PreyTaskDataState_Inactive;
			} else if (slot->id == PreySlot_Three && !g_configManager().getBoolean(TASK_HUNTING_FREE_THIRD_SLOT)) {
				slot->state = PreyTaskDataState_Locked;
			} else if (slot->id == PreySlot_Two && !isPremium()) {
				slot->state = PreyTaskDataState_Locked;
			} else {
				slot->state = PreyTaskDataState_Selection;
				slot->reloadMonsterGrid(getTaskHuntingBlackList(), getLevel());
			}

			setTaskHuntingSlotClass(slot);
		}
	}

	const auto* protocolProfile = client ? client->getProtocolProfile() : nullptr;
	const bool usesOfficialTaskboardPackets = protocolProfile
		&& protocolProfile->hasFeature(ProtocolFeature::OfficialTaskboardPackets);
	const bool canSendLegacyTaskHuntingBaseData = client
		&& g_configManager().getBoolean(TASK_HUNTING_ENABLED)
		&& !client->oldProtocol
		&& !usesOfficialTaskboardPackets;
	if (canSendLegacyTaskHuntingBaseData) {
		auto buffer = g_ioprey().getTaskHuntingBaseDate();
		client->writeToOutputBuffer(buffer);
	}
}

bool Player::isCreatureUnlockedOnTaskHunting(const std::shared_ptr<MonsterType> &mtype) const {
	if (!mtype) {
		return false;
	}

	return getBestiaryKillCount(mtype->info.raceid) >= mtype->info.bestiaryToUnlock;
}

bool Player::setTaskHuntingSlotClass(std::unique_ptr<TaskHuntingSlot> &slot) {
	if (getTaskHuntingSlotById(slot->id)) {
		return false;
	}

	taskHunting.emplace_back(std::move(slot));
	return true;
}

uint8_t Player::getBlessingCount(uint8_t index, bool storeCount) const {
	if (!storeCount) {
		if (index > 0 && index <= blessings.size()) {
			return blessings[index - 1];
		} else {
			g_logger().error("[{}] - index outside range 0-10.", __FUNCTION__);
			return 0;
		}
	}
	auto amount = kv()->scoped("summary")->scoped("blessings")->scoped(fmt::format("{}", index))->get("amount");
	return amount ? static_cast<uint8_t>(amount->getNumber()) : 0;
}

std::string Player::getBlessingsName() const {
	std::vector<std::string> blessingNames;
	for (const auto &bless : magic_enum::enum_values<Blessings>()) {
		if (hasBlessing(enumToValue(bless))) {
			std::string name = toStartCaseWithSpace(magic_enum::enum_name(bless).data());
			blessingNames.emplace_back(name);
		}
	}

	std::ostringstream os;
	if (!blessingNames.empty()) {
		// Join all elements but the last with ", " and add the last one with " and "
		for (size_t i = 0; i < blessingNames.size() - 1; ++i) {
			os << blessingNames[i] << ", ";
		}
		if (blessingNames.size() > 1) {
			os << "and ";
		}
		os << blessingNames.back() << ".";
	}

	return os.str();
}

void Player::disconnect() const {
	if (client) {
		client->disconnect();
	}
}

uint32_t Player::getIP() const {
#ifdef BUILD_TESTS
	if (testIP != 0) {
		return testIP;
	}
#endif
	return client ? client->getIP() : 0;
}

void Player::reloadTaskSlot(PreySlot_t slotid) {
	if (g_configManager().getBoolean(TASK_HUNTING_ENABLED) && client) {
		client->sendTaskHuntingData(getTaskHuntingSlotById(slotid));
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
}

const std::unique_ptr<TaskHuntingSlot> &Player::getTaskHuntingSlotById(PreySlot_t slotid) {
	if (auto it = std::ranges::find_if(taskHunting, [slotid](const std::unique_ptr<TaskHuntingSlot> &itTask) {
			return itTask->id == slotid;
		});
	    it != taskHunting.end()) {
		return *it;
	}

	return TaskHuntingSlotNull;
}

std::vector<uint16_t> Player::getTaskHuntingBlackList() const {
	std::vector<uint16_t> rt;

	std::ranges::for_each(taskHunting, [&rt](const std::unique_ptr<TaskHuntingSlot> &slot) {
		if (slot->isOccupied()) {
			rt.push_back(slot->selectedRaceId);
		} else {
			std::ranges::for_each(slot->raceIdList, [&rt](uint16_t raceId) {
				rt.push_back(raceId);
			});
		}
	});

	return rt;
}

void Player::sendTaskHuntingData() const {
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
		for (const std::unique_ptr<TaskHuntingSlot> &slot : taskHunting) {
			if (slot) {
				client->sendTaskHuntingData(slot);
			}
		}
	}
}

void Player::addTaskHuntingPoints(uint64_t amount) {
	taskHuntingPoints += amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
}

bool Player::useTaskHuntingPoints(uint64_t amount) {
	if (taskHuntingPoints < amount) {
		return false;
	}

	taskHuntingPoints -= amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints());
	}
	return true;
}

uint64_t Player::getTaskHuntingPoints() const {
	return taskHuntingPoints;
}

uint32_t Player::getTaskHuntingRerollPrice() const {
	return getLevel() * g_configManager().getNumber(TASK_HUNTING_REROLL_PRICE_LEVEL);
}

const std::unique_ptr<TaskHuntingSlot> &Player::getTaskHuntingWithCreature(uint16_t raceId) const {
	if (!g_configManager().getBoolean(TASK_HUNTING_ENABLED)) {
		return TaskHuntingSlotNull;
	}

	if (auto it = std::ranges::find_if(taskHunting, [raceId](const std::unique_ptr<TaskHuntingSlot> &itTask) {
			return itTask->selectedRaceId == raceId;
		});
	    it != taskHunting.end()) {
		return *it;
	}

	return TaskHuntingSlotNull;
}

uint32_t Player::getLoyaltyPoints() const {
	return loyaltyPoints;
}

void Player::setLoyaltyBonus(uint16_t bonus) {
	loyaltyBonusPercent = bonus;
	sendSkills();
}

void Player::setLoyaltyTitle(std::string title) {
	loyaltyTitle = std::move(title);
}

std::string Player::getLoyaltyTitle() const {
	return loyaltyTitle;
}

uint16_t Player::getLoyaltyBonus() const {
	return loyaltyBonusPercent;
}

/*******************************************************************************
 * Depot search system
 ******************************************************************************/
void Player::requestDepotItems() {
	ItemsTierCountList inventoryCache;
	uint16_t count = 0;

	const auto &depotLocker = getActiveDepotLocker();
	if (!depotLocker) {
		return;
	}

	for (const auto &locker : depotLocker->getItemList()) {
		const auto &container = locker->getContainer();
		if (!container) {
			continue;
		}

		const auto &items = container->getItems(true);
		for (const auto &containerItem : items) {
			if (!containerItem) {
				continue;
			}

			const uint16_t itemId = containerItem->getID();
			uint8_t itemTier = Item::items[itemId].upgradeClassification > 0
				? containerItem->getTier() + 1
				: 0;

			auto key = std::make_pair(itemId, itemTier);
			auto [it, inserted] = inventoryCache.try_emplace(key, containerItem->getItemAmount());
			if (!inserted) {
				it->second += containerItem->getItemAmount();
			} else {
				count++;
			}
		}
	}

	for (const auto &[itemId, itemCount] : getStashItems()) {
		if (Item::items[itemId].wareId <= 0) {
			g_logger().error("{} - Player {} has an invalid item with ID {} in stash without market flag", __FUNCTION__, getName(), itemId);
			continue;
		}

		uint8_t itemTier = Item::items[itemId].upgradeClassification > 0 ? 1 : 0;
		auto key = std::make_pair(itemId, itemTier);
		auto [it, inserted] = inventoryCache.try_emplace(key, itemCount);
		if (!inserted) {
			it->second += itemCount;
		} else {
			count++;
		}
	}

	setDepotSearchIsOpen(1, 0);
	sendDepotItems(inventoryCache, count);
}

void Player::requestDepotSearchItem(uint16_t itemId, uint8_t tier) {
	ItemVector depotItems;
	ItemVector inboxItems;
	uint32_t depotCount = 0;
	uint32_t inboxCount = 0;
	uint32_t stashCount = 0;

	if (const ItemType &iType = Item::items[itemId];
	    iType.wareId > 0 && tier == 0) {
		stashCount = getStashItemCount(itemId);
	}

	const auto &depotLocker = getActiveDepotLocker();
	if (!depotLocker) {
		return;
	}

	for (const auto &locker : depotLocker->getItemList()) {
		const auto &c = locker->getContainer();
		if (!c || c->empty()) {
			continue;
		}

		inboxItems.reserve(inboxItems.size());
		depotItems.reserve(depotItems.size());

		for (ContainerIterator it = c->iterator(); it.hasNext(); it.advance()) {
			const auto item = *it;
			if (!item || item->getID() != itemId || item->getTier() != tier) {
				continue;
			}

			if (c->isInbox()) {
				if (inboxItems.size() < 255) {
					inboxItems.emplace_back(item);
				}
				inboxCount += Item::countByType(item, -1);
			} else {
				if (depotItems.size() < 255) {
					depotItems.emplace_back(item);
				}
				depotCount += Item::countByType(item, -1);
			}
		}
	}

	setDepotSearchIsOpen(itemId, tier);
	sendDepotSearchResultDetail(itemId, tier, depotCount, depotItems, inboxCount, inboxItems, stashCount);
}

void Player::retrieveAllItemsFromDepotSearch(uint16_t itemId, uint8_t tier, bool isDepot) {
	const auto &depotLocker = getActiveDepotLocker();
	if (!depotLocker) {
		return;
	}

	std::vector<std::shared_ptr<Item>> itemsVector;
	for (const auto &locker : depotLocker->getItemList()) {
		const auto &c = locker->getContainer();
		if (!c || c->empty() ||
		    // Retrieve from inbox.
		    (c->isInbox() && isDepot) ||
		    // Retrieve from depot.
		    (!c->isInbox() && !isDepot)) {
			continue;
		}

		for (ContainerIterator it = c->iterator(); it.hasNext(); it.advance()) {
			const auto &item = *it;
			if (!item) {
				continue;
			}

			if (item->getID() == itemId && item->getTier() == depotSearchOnItem.second) {
				itemsVector.emplace_back(item);
			}
		}
	}

	uint32_t totalCount = 0;
	for (const auto &item : itemsVector) {
		totalCount += item->getItemAmount();
	}

	double freeCap = getFreeCapacity();
	const ItemType &it = Item::items[itemId];
	double unitWeight = it.weight;

	uint32_t maxByWeight = unitWeight > 0.0
		? static_cast<uint32_t>(freeCap / unitWeight)
		: totalCount;
	uint32_t retrievableCount = std::min(totalCount, maxByWeight);

	uint32_t actuallyRetrieved = 0;
	AddItemBatchOptions options;
	options.tier = tier;
	auto returnValue = addItemBatch(itemId, retrievableCount, actuallyRetrieved, options);

	if (returnValue != RETURNVALUE_NOERROR) {
		sendCancelMessage(returnValue);
		return;
	}

	if (actuallyRetrieved == 0) {
		sendCancelMessage(RETURNVALUE_NOTENOUGHCAPACITY);
		return;
	}

	uint32_t totalRemoved = 0;
	for (const auto &item : itemsVector) {
		if (totalRemoved >= actuallyRetrieved) {
			break;
		}
		uint16_t amountToRemove = std::min<uint16_t>(
			static_cast<uint16_t>(actuallyRetrieved - totalRemoved),
			item->getItemAmount()
		);
		if (removeItem(item, amountToRemove) == RETURNVALUE_NOERROR) {
			totalRemoved += amountToRemove;
		}
	}

	updateState();

	if (totalRemoved != actuallyRetrieved) {
		g_logger().error(
			"[retrieveAllItemsFromDepotSearch] Removed ({}) != Inserted ({}) for itemId: {}, player: {}",
			totalRemoved, actuallyRetrieved, itemId, getName()
		);
	}

	if (actuallyRetrieved < retrievableCount) {
		sendCancelMessage(RETURNVALUE_NOTENOUGHCAPACITY);
	}

	requestDepotSearchItem(itemId, tier);
}

void Player::openContainerFromDepotSearch(const Position &pos) {
	if (!isDepotSearchOpen()) {
		sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		return;
	}

	const auto &item = getItemFromDepotSearch(depotSearchOnItem.first, pos);
	if (!item) {
		sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		return;
	}

	const auto &container = item->getParent() ? item->getParent()->getContainer() : nullptr;
	if (!container) {
		sendCancelMessage(RETURNVALUE_NOTPOSSIBLE);
		return;
	}

	g_actions().useItem(static_self_cast<Player>(), pos, 0, container, false);
}

std::shared_ptr<Item> Player::getItemFromDepotSearch(uint16_t itemId, const Position &pos) {
	const auto &depotLocker = getActiveDepotLocker();
	if (!depotLocker) {
		return nullptr;
	}

	uint8_t index = 0;
	for (const auto &locker : depotLocker->getItemList()) {
		const auto &c = locker->getContainer();
		if (!c || c->empty() || (c->isInbox() && pos.y != 0x21) || // From inbox.
		    (!c->isInbox() && pos.y != 0x20)) { // From depot.
			continue;
		}

		for (ContainerIterator it = c->iterator(); it.hasNext(); it.advance()) {
			const auto &item = *it;
			if (!item || item->getID() != itemId || item->getTier() != depotSearchOnItem.second) {
				continue;
			}

			if (pos.z == index) {
				return item;
			}
			index++;
		}
	}

	return nullptr;
}

std::pair<std::vector<std::shared_ptr<Item>>, std::map<uint16_t, std::map<uint8_t, uint32_t>>> Player::requestLockerItems(const std::shared_ptr<DepotLocker> &depotLocker, bool sendToClient, uint8_t tier) const {
	if (!depotLocker) {
		g_logger().error("{} - Depot locker is nullptr", __FUNCTION__);
		return {};
	}

	std::map<uint16_t, std::map<uint8_t, uint32_t>> lockerItems;
	std::vector<std::shared_ptr<Item>> itemVector;
	std::vector<std::shared_ptr<Container>> containers { depotLocker };

	for (size_t i = 0; i < containers.size(); ++i) {
		const auto &container = containers[i];

		for (const auto &item : container->getItemList()) {
			const auto &lockerContainers = item->getContainer();
			if (lockerContainers && !lockerContainers->empty()) {
				containers.emplace_back(lockerContainers);
				continue;
			}

			const ItemType &itemType = Item::items[item->getID()];
			if (item->isStoreItem() || itemType.wareId == 0) {
				continue;
			}

			if (lockerContainers && (!itemType.isContainer() || lockerContainers->capacity() != itemType.maxItems)) {
				continue;
			}

			if (!item->hasMarketAttributes() || (!sendToClient && item->getTier() != tier)) {
				continue;
			}

			lockerItems[itemType.wareId][item->getTier()] += Item::countByType(item, -1);
			itemVector.emplace_back(item);
		}
	}

	StashItemList stashToSend = getStashItems();
	for (const auto &[itemId, itemCount] : stashToSend) {
		const ItemType &itemType = Item::items[itemId];
		if (itemType.wareId != 0) {
			lockerItems[itemType.wareId][0] += itemCount;
		}
	}

	return { itemVector, lockerItems };
}

/**
    This function returns a pair of an array of items and a 16-bit integer from a DepotLocker instance, a 8-bit byte and a 16-bit integer.
    @param depotLocker The instance of DepotLocker from which to retrieve items.
    @param tier The 8-bit byte that specifies the level of the tier to search.
    @param itemId The 16-bit integer that specifies the ID of the item to search for.
    @return A pair of an array of items and a 16-bit integer, where the array of items is filled with all items from the
    locker with the specified id and the 16-bit integer is the total items found.
    */

std::pair<std::vector<std::shared_ptr<Item>>, uint16_t> Player::getLockerItemsAndCountById(const std::shared_ptr<DepotLocker> &depotLocker, uint8_t tier, uint16_t itemId) const {
	std::vector<std::shared_ptr<Item>> lockerItems;
	const auto &[itemVector, itemMap] = requestLockerItems(depotLocker, false, tier);
	uint16_t totalCount = 0;
	for (const auto &item : itemVector) {
		if (!item || item->getID() != itemId) {
			continue;
		}

		totalCount++;
		lockerItems.emplace_back(item);
	}

	return std::make_pair(lockerItems, totalCount);
}

bool Player::saySpell(SpeakClasses type, const std::string &text, bool isGhostMode, const Spectators* spectatorsPtr, const Position* pos) {
	if (text.empty()) {
		g_logger().debug("{} - Spell text is empty for player {}", __FUNCTION__, getName());
		return false;
	}

	if (!pos) {
		pos = &getPosition();
	}

	Spectators spectators;

	if (!spectatorsPtr || spectatorsPtr->empty()) {
		// This somewhat complex construct ensures that the cached Spectators
		// is used if available and if it can be used, else a local vector is
		// used (hopefully the compiler will optimize away the construction of
		// the temporary when it's not used).
		if (type != TALKTYPE_YELL && type != TALKTYPE_MONSTER_YELL) {
			spectators.find<Creature>(*pos, false, MAP_MAX_CLIENT_VIEW_PORT_X, MAP_MAX_CLIENT_VIEW_PORT_X, MAP_MAX_CLIENT_VIEW_PORT_Y, MAP_MAX_CLIENT_VIEW_PORT_Y);
		} else {
			spectators.find<Creature>(*pos, true, (MAP_MAX_CLIENT_VIEW_PORT_X + 1) * 2, (MAP_MAX_CLIENT_VIEW_PORT_X + 1) * 2, (MAP_MAX_CLIENT_VIEW_PORT_Y + 1) * 2, (MAP_MAX_CLIENT_VIEW_PORT_Y + 1) * 2);
		}
	} else {
		spectators = (*spectatorsPtr);
	}

	int32_t valueEmote = 0;
	// Send to client
	for (const auto &spectator : spectators) {
		if (const auto &tmpPlayer = spectator->getPlayer()) {
			if (g_configManager().getBoolean(EMOTE_SPELLS)) {
				valueEmote = tmpPlayer->getStorageValue(STORAGEVALUE_EMOTE);
			}
			if (!isGhostMode || tmpPlayer->canSeeCreature(static_self_cast<Player>())) {
				if (valueEmote == 1) {
					tmpPlayer->sendCreatureSay(static_self_cast<Player>(), TALKTYPE_MONSTER_SAY, text, pos);
				} else {
					tmpPlayer->sendCreatureSay(static_self_cast<Player>(), TALKTYPE_SPELL_USE, text, pos);
				}
			}
		}
	}

	// Execute lua event method
	for (const auto &spectator : spectators) {
		const auto &tmpPlayer = spectator->getPlayer();
		if (!tmpPlayer) {
			continue;
		}

		tmpPlayer->onCreatureSay(static_self_cast<Player>(), type, text);
	}
	return true;
}

void Player::setDead(bool isDead) {
	m_isDead = isDead;
	const auto &thisPlayer = static_self_cast<Player>();
	if (isDead) {
		g_game().addDeadPlayer(thisPlayer);
	} else {
		g_game().removeDeadPlayer(getName());
	}
}

bool Player::isDead() const {
	return m_isDead;
}

void Player::triggerMomentum() {
	const auto &item = getInventoryItem(CONST_SLOT_HEAD);
	if (!item) {
		return;
	}

	if (!item->getTier()) {
		return;
	}

	double_t chance = item->getMomentumChance();
	const auto &playerBoots = getInventoryItem(CONST_SLOT_FEET);
	if (playerBoots && playerBoots->getTier()) {
		double_t amplificationChange = playerBoots->getAmplificationChance() / 100;
		chance *= 1 + amplificationChange;
	}

	chance += m_wheelPlayer.getBonusData().momentum;
	double_t randomChance = uniform_random(0, 10000) / 100.;
	if (getZoneType() != ZONE_PROTECTION && hasCondition(CONDITION_INFIGHT) && ((OTSYS_TIME() / 1000) % 2) == 0 && chance > 0 && randomChance < chance) {
		bool triggered = false;
		auto it = conditions.begin();
		while (it != conditions.end()) {
			const auto condItem = *it;
			const ConditionType_t type = condItem->getType();
			constexpr auto maxu16 = std::numeric_limits<uint16_t>::max();
			const auto checkSpellId = condItem->getSubId();
			auto spellId = checkSpellId > maxu16 ? 0u : static_cast<uint16_t>(checkSpellId);
			const int32_t ticks = condItem->getTicks();
			const int32_t newTicks = (ticks <= 2000) ? 0 : ticks - 2000;
			triggered = true;
			if (type == CONDITION_SPELLCOOLDOWN || (type == CONDITION_SPELLGROUPCOOLDOWN && spellId > SPELLGROUP_SUPPORT)) {
				condItem->setTicks(newTicks);
				type == CONDITION_SPELLGROUPCOOLDOWN ? sendSpellGroupCooldown(static_cast<SpellGroup_t>(spellId), newTicks) : sendSpellCooldown(spellId, newTicks);
			}
			++it;
		}
		if (triggered) {
			g_game().addMagicEffect(getPosition(), CONST_ME_HOURGLASS);
			sendTextMessage(MESSAGE_ATTENTION, "Momentum was triggered.");
		}
	}
}

void Player::clearCooldowns(bool spenders /* = false */, bool builders /* = false */, int32_t ticks /* = 0 */) {
	auto it = conditions.begin();
	while (it != conditions.end()) {
		const auto &condItem = *it;
		if (!condItem) {
			++it;
			continue;
		}

		const ConditionType_t type = condItem->getType();
		constexpr auto maxu16 = std::numeric_limits<uint16_t>::max();
		const auto checkSpellId = condItem->getSubId();
		auto spellId = checkSpellId > maxu16 ? 0u : static_cast<uint16_t>(checkSpellId);
		const auto &spell = g_spells().getInstantSpellById(spellId);
		if (!spell) {
			if (type == CONDITION_SPELLCOOLDOWN) {
				++it;
				g_logger().error("{} - Player {} has a cooldown for an invalid spellId {}.", __FUNCTION__, getName(), spellId);
				continue;
			} else if (type == CONDITION_SPELLGROUPCOOLDOWN) {
				// Allow clearing group even without spell
				condItem->setTicks(ticks > 0 ? std::max(0, condItem->getTicks() - ticks) : 0);
				uint32_t updatedTicks = std::max<uint32_t>(0, condItem->getTicks());
				sendSpellGroupCooldown(static_cast<SpellGroup_t>(spellId), updatedTicks);
				++it;
				continue;
			}
		}
		if (type == CONDITION_SPELLCOOLDOWN || type == CONDITION_SPELLGROUPCOOLDOWN) {
			if ((spenders && spell && spell->isSpender()) || (builders && spell && spell->isBuilder()) || (!spenders && !builders)) {
				condItem->setTicks(ticks > 0 ? std::max(0, condItem->getTicks() - ticks) : 0);
				uint32_t updatedTicks = std::max<uint32_t>(0, condItem->getTicks());
				type == CONDITION_SPELLGROUPCOOLDOWN ? sendSpellGroupCooldown(static_cast<SpellGroup_t>(spellId), updatedTicks) : sendSpellCooldown(spellId, updatedTicks);
			}
		}
		++it;
	}
}

void Player::triggerTranscendence() {
	if (wheel().getOnThinkTimer(WheelOnThink_t::AVATAR_FORGE) > OTSYS_TIME()) {
		return;
	}

	const auto &item = getInventoryItem(CONST_SLOT_LEGS);
	if (item == nullptr) {
		return;
	}

	if (!item->getTier()) {
		return;
	}

	double_t chance = item->getTranscendenceChance();
	const auto &playerBoots = getInventoryItem(CONST_SLOT_FEET);
	if (playerBoots && playerBoots->getTier()) {
		double_t amplificationChange = playerBoots->getAmplificationChance() / 100;
		chance *= 1 + amplificationChange;
	}

	const double_t randomChance = uniform_random(0, 10000) / 100.;
	if (getZoneType() != ZONE_PROTECTION && checkLastAggressiveActionWithin(2000) && ((OTSYS_TIME() / 1000) % 2) == 0 && chance > 0 && randomChance < chance) {
		int64_t duration = g_configManager().getNumber(TRANSCENDENCE_AVATAR_DURATION);
		const auto &outfitCondition = Condition::createCondition(CONDITIONID_COMBAT, CONDITION_OUTFIT, duration, 0)->static_self_cast<ConditionOutfit>();
		Outfit_t outfit;
		outfit.lookType = getVocation()->getAvatarLookType();
		outfitCondition->setOutfit(outfit);
		addCondition(outfitCondition);
		wheel().setOnThinkTimer(WheelOnThink_t::AVATAR_FORGE, OTSYS_TIME() + duration);
		g_game().addMagicEffect(getPosition(), CONST_ME_AVATAR_APPEAR);

		sendSkills();
		sendStats();
		sendBasicData();

		sendTextMessage(MESSAGE_ATTENTION, "Transcendence was triggered.");

		// Send player data after transcendence timer expire
		const auto &task = createPlayerTask(
			std::max<uint32_t>(SCHEDULER_MINTICKS, duration),
			[playerId = getID()] {
				const auto &player = g_game().getPlayerByID(playerId);
				if (player) {
					player->sendSkills();
					player->sendStats();
					player->sendBasicData();
				}
			},
			__FUNCTION__
		);
		task->setLane(DispatcherLane::PlayerAction);
		task->setProducerToken(getID());
		auto eventId = g_dispatcher().scheduleEvent(task);
		if (eventId == 0) {
			task->setLane(DispatcherLane::Maintenance);
			eventId = g_dispatcher().scheduleEvent(task);
			if (eventId == 0) {
				g_logger().warn("[Player::triggerTranscendence] Failed to schedule the post-transcendence refresh for player {}", getName());
			}
		}

		wheel().sendGiftOfLifeCooldown();
		g_game().reloadCreature(getPlayer());
	}
}

// Forge system
void Player::forgeFuseItems(ForgeAction_t actionType, uint16_t firstItemId, uint8_t tier, uint16_t secondItemId, bool success, bool reduceTierLoss, bool convergence, uint8_t bonus, uint8_t coreCount) {
	if (getFreeBackpackSlots() == 0) {
		sendCancelMessage(RETURNVALUE_NOTENOUGHROOM);
		return;
	}

	ForgeHistory history;
	history.actionType = actionType;
	history.tier = tier;
	history.success = success;
	history.tierLoss = reduceTierLoss;

	const auto &firstForgingItem = getForgeItemFromId(firstItemId, tier);
	if (!firstForgingItem) {
		g_logger().error("[Log 1] Player with name {} failed to fuse item with id {}", getName(), firstItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	const auto &secondForgingItem = getForgeItemFromId(secondItemId, tier, firstForgingItem);
	if (!secondForgingItem) {
		g_logger().error("[Log 2] Player with name {} failed to fuse item with id {}", getName(), secondItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	// Pre-validate all resources before mutating player inventory.
	// All parameters (convergence, success, bonus, coreCount, tier) are already
	// known, so we can compute expected costs and abort before removing anything.
	{
		const auto configKey = convergence ? FORGE_CONVERGENCE_FUSION_DUST_COST : FORGE_FUSION_DUST_COST;
		const auto dustCost = static_cast<uint64_t>(g_configManager().getNumber(configKey));

		// Dust check: convergence always spends dust; success skips only on bonus 1.
		if ((convergence || !success || bonus != 1) && getForgeDusts() < dustCost) {
			g_logger().error("[{}] Not enough dust to forge for player {}", __FUNCTION__, getName());
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		// Core check: convergence needs no cores; success skips on bonus 2.
		if (!convergence && (!success || bonus != 2) && coreCount != 0
		    && !hasItemCountById(ITEM_FORGE_CORE, coreCount, true)) {
			g_logger().error("[{}] Not enough forge cores for player {}", __FUNCTION__, getName());
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		// Gold check: only skipped when success && bonus == 3.
		if (convergence || !success || bonus != 3) {
			bool hasMatchingClassification = false;
			uint64_t preGoldCost = 0;
			for (const auto* itemClassification : g_game().getItemsClassifications()) {
				if (!itemClassification || itemClassification->id != firstForgingItem->getClassification()) {
					continue;
				}
				hasMatchingClassification = true;
				if (!itemClassification->tiers.contains(tier + 1)) {
					g_logger().error("[{}] Tier {} not found in classification {} for player {}", __FUNCTION__, tier + 1, itemClassification->id, getName());
					sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
					return;
				}
				const auto &tierPrices = itemClassification->tiers.at(tier + 1);
				preGoldCost = convergence ? tierPrices.convergenceFusionPrice : tierPrices.regularPrice;
				break;
			}
			if (!hasMatchingClassification) {
				g_logger().error("[{}] Failed to find classification {} for player {}", __FUNCTION__, firstForgingItem->getClassification(), getName());
				sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
				return;
			}
			if (getMoney() + getBankBalance() < preGoldCost) {
				g_logger().error("[{}] Not enough money to forge for player {}", __FUNCTION__, getName());
				sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
				return;
			}
		}
	}

	const auto &exaltationChest = Item::CreateItem(ITEM_EXALTATION_CHEST, 1);
	if (!exaltationChest) {
		g_logger().error("Failed to create exaltation chest");
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	const auto &exaltationContainer = exaltationChest->getContainer();
	if (!exaltationContainer) {
		g_logger().error("Failed to create exaltation container");
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	auto returnValue = g_game().internalAddItem(static_self_cast<Player>(), exaltationContainer, INDEX_WHEREEVER);
	if (returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("Failed to add exaltation chest to player with name {}", getName());
		sendForgeError(returnValue);
		return;
	}

	if (returnValue = g_game().internalRemoveItem(firstForgingItem, 1);
	    returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 1] Failed to remove forge item {} from player with name {}", firstItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	if (returnValue = g_game().internalRemoveItem(secondForgingItem, 1);
	    returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 2] Failed to remove forge item {} from player with name {}", secondItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	const auto &firstForgedItem = Item::CreateItem(firstItemId, 1);
	if (!firstForgedItem) {
		g_logger().error("[Log 3] Player with name {} failed to fuse item with id {}", getName(), firstItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	returnValue = g_game().internalAddItem(exaltationContainer, firstForgedItem, INDEX_WHEREEVER);
	if (returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 1] Failed to add forge item {} from player with name {}", firstItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	auto configKey = convergence ? FORGE_CONVERGENCE_FUSION_DUST_COST : FORGE_FUSION_DUST_COST;
	auto dustCost = static_cast<uint64_t>(g_configManager().getNumber(configKey));
	if (convergence) {
		firstForgedItem->setTier(tier + 1);
		history.dustCost = dustCost;
		setForgeDusts(getForgeDusts() - dustCost);

		uint64_t cost = 0;
		for (const auto* itemClassification : g_game().getItemsClassifications()) {
			if (!itemClassification || itemClassification->id != firstForgingItem->getClassification()) {
				continue;
			}

			for (const auto &[mapTier, mapPrice] : itemClassification->tiers) {
				if (mapTier == firstForgingItem->getTier() + 1) {
					cost = mapPrice.convergenceFusionPrice;
					break;
				}
			}
			break;
		}
		if (!g_game().removeMoney(static_self_cast<Player>(), cost, 0, true)) {
			g_logger().error("[{}] Failed to remove {} gold from player with name {}", __FUNCTION__, cost, getName());
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}
		g_metrics().addCounter("balance_decrease", cost, { { "player", getName() }, { "context", "forge_convergence_fuse" } });
		history.cost = cost;
	} else {
		firstForgedItem->setTier(tier);
		const auto &secondForgedItem = Item::CreateItem(secondItemId, 1);
		if (!secondForgedItem) {
			g_logger().error("[Log 4] Player with name {} failed to fuse item with id {}", getName(), secondItemId);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		secondForgedItem->setTier(tier);
		returnValue = g_game().internalAddItem(exaltationContainer, secondForgedItem, INDEX_WHEREEVER);
		if (returnValue != RETURNVALUE_NOERROR) {
			g_logger().error("[Log 2] Failed to add forge item {} from player with name {}", secondItemId, getName());
			sendCancelMessage(getReturnMessage(returnValue));
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		if (success) {
			firstForgedItem->setTier(tier + 1);

			if (bonus != 1) {
				history.dustCost = dustCost;
				setForgeDusts(getForgeDusts() - dustCost);
			}
			if (bonus != 2) {
				if (coreCount != 0 && !removeItemCountById(ITEM_FORGE_CORE, coreCount)) {
					g_logger().error("[{}][Log 1] Failed to remove item 'id :{} count: {}' from player {}", __FUNCTION__, fmt::underlying(ITEM_FORGE_CORE), coreCount, getName());
					sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
					return;
				}
				history.coresCost = coreCount;
			}
			if (bonus != 3) {
				uint64_t cost = 0;
				for (const auto* itemClassification : g_game().getItemsClassifications()) {
					if (!itemClassification || itemClassification->id != firstForgedItem->getClassification()) {
						continue;
					}
					if (!itemClassification->tiers.contains(firstForgedItem->getTier())) {
						g_logger().error("[{}] Failed to find tier {} for item {} in classification {}", __FUNCTION__, firstForgedItem->getTier(), firstForgedItem->getClassification(), itemClassification->id);
						sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
						return;
					}
					cost = itemClassification->tiers.at(firstForgedItem->getTier()).regularPrice;
					break;
				}
				if (!g_game().removeMoney(static_self_cast<Player>(), cost, 0, true)) {
					g_logger().error("[{}] Failed to remove {} gold from player with name {}", __FUNCTION__, cost, getName());
					sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
					return;
				}
				g_metrics().addCounter("balance_decrease", cost, { { "player", getName() }, { "context", "forge_fuse" } });
				history.cost = cost;
			}

			if (bonus == 4) {
				if (tier > 0) {
					secondForgedItem->setTier(tier - 1);
				}
			} else if (bonus == 6) {
				secondForgedItem->setTier(tier + 1);
			} else if (bonus == 7 && tier + 2 <= firstForgedItem->getClassification()) {
				firstForgedItem->setTier(tier + 2);
			}

			if (bonus != 4 && bonus != 5 && bonus != 6 && bonus != 8) {
				returnValue = g_game().internalRemoveItem(secondForgedItem, 1);
				if (returnValue != RETURNVALUE_NOERROR) {
					g_logger().error("[Log 6] Failed to remove forge item {} from player with name {}", secondItemId, getName());
					sendCancelMessage(getReturnMessage(returnValue));
					sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
					return;
				}
			}
		} else {
			auto isTierLost = uniform_random(1, 100) <= (reduceTierLoss ? g_configManager().getNumber(FORGE_TIER_LOSS_REDUCTION) : 100);
			if (isTierLost) {
				if (secondForgedItem->getTier() >= 1) {
					secondForgedItem->setTier(tier - 1);
				} else {
					returnValue = g_game().internalRemoveItem(secondForgedItem, 1);
					if (returnValue != RETURNVALUE_NOERROR) {
						g_logger().error("[Log 7] Failed to remove forge item {} from player with name {}", secondItemId, getName());
						sendCancelMessage(getReturnMessage(returnValue));
						sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
						return;
					}
				}
			}
			bonus = (isTierLost ? 0 : 8);
			history.coresCost = coreCount;

			if (getForgeDusts() < dustCost) {
				g_logger().error("[Log 7] Failed to remove fuse dusts from player with name {}", getName());
				sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
				return;
			} else {
				setForgeDusts(getForgeDusts() - dustCost);
			}

			if (coreCount != 0 && !removeItemCountById(ITEM_FORGE_CORE, coreCount)) {
				g_logger().error("[{}][Log 2] Failed to remove item 'id: {}, count: {}' from player {}", __FUNCTION__, fmt::underlying(ITEM_FORGE_CORE), coreCount, getName());
				sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
				return;
			}

			uint64_t cost = 0;
			for (const auto* itemClassification : g_game().getItemsClassifications()) {
				if (!itemClassification || itemClassification->id != firstForgingItem->getClassification()) {
					continue;
				}
				if (!itemClassification->tiers.contains(firstForgingItem->getTier() + 1)) {
					g_logger().error("[{}] Failed to find tier {} for item {} in classification {}", __FUNCTION__, firstForgingItem->getTier() + 1, firstForgingItem->getClassification(), itemClassification->id);
					sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
					return;
				}
				cost = itemClassification->tiers.at(firstForgingItem->getTier() + 1).regularPrice;
				break;
			}
			if (!g_game().removeMoney(static_self_cast<Player>(), cost, 0, true)) {
				g_logger().error("[{}] Failed to remove {} gold from player with name {}", __FUNCTION__, cost, getName());
				sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
				return;
			}
			g_metrics().addCounter("balance_decrease", cost, { { "player", getName() }, { "context", "forge_fuse" } });

			history.cost = cost;
		}
	}

	history.firstItemName = firstForgingItem->getName();
	history.secondItemName = secondForgingItem->getName();
	history.bonus = bonus;
	history.createdAt = getTimeMsNow();
	history.convergence = convergence;
	registerForgeHistoryDescription(history);

	sendForgeResult(actionType, firstItemId, tier, secondItemId, tier + 1, success, bonus, coreCount, convergence);
}

void Player::forgeTransferItemTier(ForgeAction_t actionType, uint16_t donorItemId, uint8_t tier, uint16_t receiveItemId, bool convergence) {
	if (getFreeBackpackSlots() == 0) {
		sendCancelMessage(RETURNVALUE_NOTENOUGHROOM);
		return;
	}

	ForgeHistory history;
	history.actionType = actionType;
	history.tier = tier;
	history.success = true;

	const auto &donorItem = getForgeItemFromId(donorItemId, tier);
	if (!donorItem) {
		g_logger().error("[Log 1] Player with name {} failed to transfer item with id {}", getName(), donorItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	if (!convergence && donorItem->getTier() == 0) {
		g_logger().error("[{}] Player {} tried to transfer a tier-0 donor item", __FUNCTION__, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	const auto &receiveItem = getForgeItemFromId(receiveItemId, 0, donorItem);
	if (!receiveItem) {
		g_logger().error("[Log 2] Player with name {} failed to transfer item with id {}", getName(), receiveItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	if (donorItem->getClassification() != receiveItem->getClassification()) {
		g_logger().error("[{}] Player {} tried to transfer item classification {} to classification {}", __FUNCTION__, getName(), donorItem->getClassification(), receiveItem->getClassification());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	// Pre-validate all resources before mutating player inventory.
	auto configKey = convergence ? FORGE_CONVERGENCE_TRANSFER_DUST_COST : FORGE_TRANSFER_DUST_COST;
	auto dustCost = static_cast<uint64_t>(g_configManager().getNumber(configKey));
	if (getForgeDusts() < dustCost) {
		g_logger().error("[{}] Insufficient transfer dust for player with name {}", __FUNCTION__, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	uint8_t coresAmount = 0;
	uint64_t cost = 0;
	bool hasMatchingClassification = false;
	for (const auto* itemClassification : g_game().getItemsClassifications()) {
		if (!itemClassification || itemClassification->id != donorItem->getClassification()) {
			continue;
		}
		hasMatchingClassification = true;
		const uint8_t donorTier = donorItem->getTier();
		const uint8_t toTier = convergence ? donorTier : donorTier - 1;
		if (!itemClassification->tiers.contains(toTier) || !itemClassification->tiers.contains(donorTier)) {
			g_logger().error("[{}] Failed to find donor tier {} or result tier {} for item {} in classification {}", __FUNCTION__, donorTier, toTier, donorItem->getClassification(), itemClassification->id);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}
		const auto &resultTierPrices = itemClassification->tiers.at(toTier);
		const auto &donorTierPrices = itemClassification->tiers.at(donorTier);
		cost = convergence ? resultTierPrices.convergenceTransferPrice : donorTierPrices.regularPrice;
		coresAmount = resultTierPrices.corePrice;
		break;
	}
	if (!hasMatchingClassification) {
		g_logger().error("[{}] Failed to find classification {} for player {}", __FUNCTION__, donorItem->getClassification(), getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	if (!hasItemCountById(ITEM_FORGE_CORE, coresAmount, true)) {
		g_logger().error("[{}] Not enough forge cores for player {}", __FUNCTION__, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	if (getMoney() + getBankBalance() < cost) {
		g_logger().error("[{}] Not enough money to transfer for player {}", __FUNCTION__, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	// Same reasoning as forgeFuseItems: place the exaltation chest in the
	// player's inventory only after all read-only checks pass.
	const auto &exaltationChest = Item::CreateItem(ITEM_EXALTATION_CHEST, 1);
	if (!exaltationChest) {
		g_logger().error("Exaltation chest is nullptr");
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	const auto &exaltationContainer = exaltationChest->getContainer();
	if (!exaltationContainer) {
		g_logger().error("Exaltation container is nullptr");
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	auto returnValue = g_game().internalAddItem(static_self_cast<Player>(), exaltationContainer, INDEX_WHEREEVER);
	if (returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("Failed to add exaltation chest to player with name {}", getName());
		sendForgeError(returnValue);
		return;
	}

	// All resources validated — begin mutations.
	if (returnValue = g_game().internalRemoveItem(donorItem, 1);
	    returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 1] Failed to remove transfer item {} from player with name {}", donorItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	if (returnValue = g_game().internalRemoveItem(receiveItem, 1);
	    returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 2] Failed to remove transfer item {} from player with name {}", receiveItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	const auto &newReceiveItem = Item::CreateItem(receiveItemId, 1);
	if (!newReceiveItem) {
		g_logger().error("[Log 6] Player with name {} failed to fuse item with id {}", getName(), receiveItemId);
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	if (convergence) {
		newReceiveItem->setTier(tier);
	} else {
		newReceiveItem->setTier(tier - 1);
	}
	returnValue = g_game().internalAddItem(exaltationContainer, newReceiveItem, INDEX_WHEREEVER);
	if (returnValue != RETURNVALUE_NOERROR) {
		g_logger().error("[Log 7] Failed to add forge item {} from player with name {}", receiveItemId, getName());
		sendCancelMessage(getReturnMessage(returnValue));
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	setForgeDusts(getForgeDusts() - dustCost);

	if (!removeItemCountById(ITEM_FORGE_CORE, coresAmount)) {
		g_logger().error("[{}] Failed to remove item 'id: {}, count: {}' from player {}", __FUNCTION__, fmt::underlying(ITEM_FORGE_CORE), coresAmount, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}

	if (!g_game().removeMoney(static_self_cast<Player>(), cost, 0, true)) {
		g_logger().error("[{}] Failed to remove {} gold from player with name {}", __FUNCTION__, cost, getName());
		sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
		return;
	}
	history.cost = cost;
	g_metrics().addCounter("balance_decrease", cost, { { "player", getName() }, { "context", "forge_transfer" } });

	history.firstItemName = Item::items[donorItemId].name;
	history.secondItemName = newReceiveItem->getName();
	history.createdAt = getTimeMsNow();
	history.convergence = convergence;
	registerForgeHistoryDescription(history);

	sendForgeResult(actionType, donorItemId, tier, receiveItemId, convergence ? tier : tier - 1, true, 0, 0, convergence);
}

void Player::forgeResourceConversion(ForgeAction_t actionType) {
	ForgeHistory history;
	history.actionType = actionType;
	history.success = true;

	ReturnValue returnValue = RETURNVALUE_NOERROR;
	if (actionType == ForgeAction_t::DUSTTOSLIVERS) {
		auto dusts = getForgeDusts();
		auto cost = static_cast<uint16_t>(g_configManager().getNumber(FORGE_COST_ONE_SLIVER) * g_configManager().getNumber(FORGE_SLIVER_AMOUNT));
		if (cost > dusts) {
			g_logger().error("[{}] Not enough dust", __FUNCTION__);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		auto itemCount = static_cast<uint16_t>(g_configManager().getNumber(FORGE_SLIVER_AMOUNT));
		const auto &item = Item::CreateItem(ITEM_FORGE_SLIVER, itemCount);
		returnValue = g_game().internalPlayerAddItem(static_self_cast<Player>(), item);
		if (returnValue != RETURNVALUE_NOERROR) {
			g_logger().error("Failed to add {} slivers to player with name {}", itemCount, getName());
			sendCancelMessage(getReturnMessage(returnValue));
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}
		history.cost = cost;
		history.gained = 3;
		setForgeDusts(dusts - cost);
	} else if (actionType == ForgeAction_t::SLIVERSTOCORES) {
		const auto &[sliverCount, coreCount] = getForgeSliversAndCores();
		auto cost = static_cast<uint16_t>(g_configManager().getNumber(FORGE_CORE_COST));
		if (cost > sliverCount) {
			g_logger().error("[{}] Not enough sliver", __FUNCTION__);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		if (!removeItemCountById(ITEM_FORGE_SLIVER, cost)) {
			g_logger().error("[{}] Failed to remove item 'id: {}, count {}' from player {}", __FUNCTION__, fmt::underlying(ITEM_FORGE_SLIVER), cost, getName());
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		if (const auto &item = Item::CreateItem(ITEM_FORGE_CORE, 1);
		    item) {
			returnValue = g_game().internalPlayerAddItem(static_self_cast<Player>(), item);
		}
		if (returnValue != RETURNVALUE_NOERROR) {
			g_logger().error("Failed to add one core to player with name {}", getName());
			sendCancelMessage(getReturnMessage(returnValue));
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		history.cost = cost;
		history.gained = 1;
	} else {
		const auto dustLevel = getForgeDustLevel();
		const auto configuredMaximum = static_cast<uint64_t>(g_configManager().getNumber(FORGE_MAX_DUST));
		if (configuredMaximum > ForgeDustLimit::MAXIMUM
		    || dustLevel < ForgeDustLimit::BASE
		    || dustLevel > configuredMaximum
		    || (dustLevel - ForgeDustLimit::BASE) % ForgeDustLimit::INCREASE != 0) {
			g_logger().error(
				"[{}] Invalid forge dust capacity configuration/state: maximum {}, current {}",
				__FUNCTION__, configuredMaximum, dustLevel
			);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		if (dustLevel + ForgeDustLimit::INCREASE > configuredMaximum) {
			g_logger().error("[{}] Maximum level reached", __FUNCTION__);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		const auto completedUpgrades = (dustLevel - ForgeDustLimit::BASE) / ForgeDustLimit::INCREASE;
		const auto upgradeCost = ForgeDustLimit::BASE_UPGRADE_COST + completedUpgrades;
		if (const auto dusts = getForgeDusts();
		    upgradeCost > dusts) {
			g_logger().error("[{}] Not enough dust", __FUNCTION__);
			sendForgeError(RETURNVALUE_CONTACTADMINISTRATOR);
			return;
		}

		history.cost = upgradeCost;
		history.gained = dustLevel + ForgeDustLimit::INCREASE;
		removeForgeDusts(upgradeCost);
		addForgeDustLevel(ForgeDustLimit::INCREASE);
	}

	history.createdAt = getTimeMsNow();
	registerForgeHistoryDescription(history);
	if (actionType == ForgeAction_t::INCREASELIMIT) {
		sendOpenForge();
	} else {
		sendForgingData();
	}
}

void Player::forgeHistory(uint16_t page, uint8_t entriesPerPage) const {
	sendForgeHistory(page, entriesPerPage);
}

void Player::sendOpenForge() const {
	if (client) {
		client->sendOpenForge();
	}
}

void Player::sendForgeError(ReturnValue returnValue) const {
	if (client) {
		client->sendForgeError(returnValue);
	}
}

void Player::sendForgeResult(ForgeAction_t actionType, uint16_t leftItemId, uint8_t leftTier, uint16_t rightItemId, uint8_t rightTier, bool success, uint8_t bonus, uint8_t coreCount, bool convergence) const {
	if (client) {
		client->sendForgeResult(actionType, leftItemId, leftTier, rightItemId, rightTier, success, bonus, coreCount, convergence);
	}
}

void Player::sendForgeHistory(uint16_t page, uint8_t entriesPerPage) const {
	if (client) {
		client->sendForgeHistory(page, entriesPerPage);
	}
}

void Player::closeForgeWindow() const {
	if (client) {
		client->closeForgeWindow();
	}
}

void Player::setForgeDusts(uint64_t amount) {
	forgeDusts = amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints(), getForgeDusts());
	}
}

void Player::addForgeDusts(uint64_t amount) {
	forgeDusts += amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints(), getForgeDusts());
	}
}

void Player::removeForgeDusts(uint64_t amount) {
	forgeDusts = std::max<uint64_t>(0, forgeDusts - amount);
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints(), getForgeDusts());
	}
}

uint64_t Player::getForgeDusts() const {
	return forgeDusts;
}

void Player::addForgeDustLevel(uint64_t amount) {
	forgeDustLevel += amount;
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints(), getForgeDusts());
	}
}

void Player::removeForgeDustLevel(uint64_t amount) {
	forgeDustLevel = std::max<uint64_t>(0, forgeDustLevel - amount);
	if (client) {
		client->sendResourcesBalance(getMoney(), getBankBalance(), getPreyCards(), getTaskHuntingPoints(), getForgeDusts());
	}
}

uint64_t Player::getForgeDustLevel() const {
	return forgeDustLevel;
}

void Player::registerForgeHistoryDescription(ForgeHistory history) {
	std::string successfulString = history.success ? "Successful" : "Unsuccessful";
	std::string historyTierString = history.tier > 0 ? "tier - 1" : "consumed";
	std::string price = history.bonus != 3 ? formatPrice(std::to_string(history.cost), true) : "0";
	std::stringstream detailsResponse;
	auto itemId = Item::items.getItemIdByName(history.firstItemName);
	const ItemType &itemType = Item::items[itemId];
	if (history.actionType == ForgeAction_t::FUSION) {
		if (history.success) {
			detailsResponse << fmt::format(
				"{:s}{:s} <br><br>"
				"Fusion partners:"
				"<ul> "
				"<li>"
				"First item: {:s} {:s}, tier {:s}"
				"</li>"
				"<li>"
				"Second item: {:s} {:s}, tier {:s}"
				"</li>"
				"</ul>"
				"<br>"
				"Result:"
				"<ul> "
				"<li>"
				"First item: tier + 1"
				"</li>"
				"<li>"
				"Second item: {:s}"
				"</li>"
				"</ul>"
				"<br>"
				"Invested:"
				"<ul>"
				"<li>"
				"{:d} cores"
				"</li>"
				"<li>"
				"{:d} dust"
				"</li>"
				"<li>"
				"{:s} gold"
				"</li>"
				"</ul>",
				successfulString,
				history.convergence ? " (convergence)" : "",
				itemType.article, itemType.name, std::to_string(history.tier),
				itemType.article, itemType.name, std::to_string(history.tier),
				history.bonus == 8 ? "unchanged" : "consumed",
				history.coresCost, history.dustCost, price
			);
		} else {
			detailsResponse << fmt::format(
				"{:s}{:s} <br><br>"
				"Fusion partners:"
				"<ul> "
				"<li>"
				"First item: {:s} {:s}, tier {:s}"
				"</li>"
				"<li>"
				"Second item: {:s} {:s}, tier {:s}"
				"</li>"
				"</ul>"
				"<br>"
				"Result:"
				"<ul> "
				"<li>"
				"First item: unchanged"
				"</li>"
				"<li>"
				"Second item: {:s}"
				"</li>"
				"</ul>"
				"<br>"
				"Invested:"
				"<ul>"
				"<li>"
				"{:d} cores"
				"</li>"
				"<li>"
				"100 dust"
				"</li>"
				"<li>"
				"{:s} gold"
				"</li>"
				"</ul>",
				successfulString,
				history.convergence ? " (convergence)" : "",
				itemType.article, itemType.name, std::to_string(history.tier),
				itemType.article, itemType.name, std::to_string(history.tier),
				history.bonus == 8 ? "unchanged" : historyTierString,
				history.coresCost, price
			);
		}
	} else if (history.actionType == ForgeAction_t::TRANSFER) {
		detailsResponse << fmt::format(
			"{:s}{:s} <br><br>"
			"Transfer partners:"
			"<ul> "
			"<li>"
			"First item: {:s} {:s}, tier {:s}"
			"</li>"
			"<li>"
			"Second item: {:s} {:s}, tier {:s}"
			"</li>"
			"</ul>"
			"<br>"
			"Result:"
			"<ul> "
			"<li>"
			"First item: {:s} {:s}, tier {:s}"
			"</li>"
			"<li>"
			"Second item: {:s} {:s}, {:s}"
			"</li>"
			"</ul>"
			"<br>"
			"Invested:"
			"<ul>"
			"<li>"
			"1 cores"
			"</li>"
			"<li>"
			"100 dust"
			"</li>"
			"<li>"
			"{:s} gold"
			"</li>"
			"</ul>",
			successfulString,
			history.convergence ? " (convergence)" : "",
			itemType.article, itemType.name, std::to_string(history.tier),
			itemType.article, itemType.name, std::to_string(history.tier),
			itemType.article, itemType.name, std::to_string(history.tier),
			itemType.article, itemType.name, std::to_string(history.tier),
			price
		);
	} else if (history.actionType == ForgeAction_t::DUSTTOSLIVERS) {
		detailsResponse << fmt::format("Converted {:d} dust to {:d} slivers.", history.cost, history.gained);
	} else if (history.actionType == ForgeAction_t::SLIVERSTOCORES) {
		history.actionType = ForgeAction_t::DUSTTOSLIVERS;
		detailsResponse << fmt::format("Converted {:d} slivers to {:d} exalted core.", history.cost, history.gained);
	} else if (history.actionType == ForgeAction_t::INCREASELIMIT) {
		history.actionType = ForgeAction_t::DUSTTOSLIVERS;
		detailsResponse << fmt::format("Spent {:d} dust to increase the dust limit to {:d}.", history.cost, history.gained);
	} else {
		detailsResponse << "(unknown)";
	}

	history.description = detailsResponse.str();

	forgeHistory().add(history);
}

// Quickloot

void Player::openPlayerContainers() {
	std::vector<std::pair<uint8_t, std::shared_ptr<Container>>> openContainersList;

	for (int32_t i = CONST_SLOT_FIRST; i <= CONST_SLOT_LAST; i++) {
		const auto &item = inventory[i];
		if (!item) {
			continue;
		}

		const auto &itemContainer = item->getContainer();
		if (itemContainer) {
			const auto &cid = item->getAttribute<int64_t>(ItemAttribute_t::OPENCONTAINER);
			if (cid > 0) {
				openContainersList.emplace_back(cid, itemContainer);
			}
			for (ContainerIterator it = itemContainer->iterator(); it.hasNext(); it.advance()) {
				const auto &subContainer = (*it)->getContainer();
				if (subContainer) {
					const auto &subcid = (*it)->getAttribute<uint8_t>(ItemAttribute_t::OPENCONTAINER);
					if (subcid > 0) {
						openContainersList.emplace_back(subcid, subContainer);
					}
				}
			}
		}
	}

	std::ranges::sort(openContainersList, [](const std::pair<uint8_t, std::shared_ptr<Container>> &left, const std::pair<uint8_t, std::shared_ptr<Container>> &right) {
		return left.first < right.first;
	});

	for (const auto &[containerId, container] : openContainersList) {
		addContainer(containerId - 1, container);
		onSendContainer(container);
	}
}

// Quickloot

void Player::sendLootContainers() const {
	if (client) {
		client->sendLootContainers();
	}
}

void Player::sendPlayerTyping(const std::shared_ptr<Creature> &creature, uint8_t typing) const {
	if (!client) {
		return;
	}

	client->sendPlayerTyping(creature, typing);
}

void Player::sendSingleSoundEffect(const Position &pos, SoundEffect_t id, SourceEffect_t source) const {
	if (client) {
		client->sendSingleSoundEffect(pos, id, source);
	}
}

void Player::sendDoubleSoundEffect(const Position &pos, SoundEffect_t mainSoundId, SourceEffect_t mainSource, SoundEffect_t secondarySoundId, SourceEffect_t secondarySource) const {
	if (client) {
		client->sendDoubleSoundEffect(pos, mainSoundId, mainSource, secondarySoundId, secondarySource);
	}
}

void Player::sendAmbientSoundEffect(const SoundAmbientEffect_t id) const {
	if (client) {
		client->sendAmbientSoundEffect(id);
	}
}

void Player::sendMusicSoundEffect(const SoundMusicEffect_t id) const {
	if (client) {
		client->sendMusicSoundEffect(id);
	}
}

SoundEffect_t Player::getAttackSoundEffect() const {
	const auto &tool = getWeapon();
	if (tool == nullptr) {
		return SoundEffect_t::HUMAN_CLOSE_ATK_FIST;
	}

	const ItemType &it = Item::items[tool->getID()];
	if (it.weaponType == WEAPON_NONE || it.weaponType == WEAPON_SHIELD) {
		return SoundEffect_t::HUMAN_CLOSE_ATK_FIST;
	}

	switch (it.weaponType) {
		case WEAPON_AXE: {
			return SoundEffect_t::MELEE_ATK_AXE;
		}
		case WEAPON_SWORD: {
			return SoundEffect_t::MELEE_ATK_SWORD;
		}
		case WEAPON_CLUB: {
			return SoundEffect_t::MELEE_ATK_CLUB;
		}
		case WEAPON_AMMO:
		case WEAPON_DISTANCE: {
			if (tool->getAmmoType() == AMMO_BOLT) {
				return SoundEffect_t::DIST_ATK_CROSSBOW;
			}
			if (tool->getAmmoType() == AMMO_ARROW) {
				return SoundEffect_t::DIST_ATK_BOW;
			}
			return SoundEffect_t::DIST_ATK_THROW;

			break;
		}
		case WEAPON_WAND: {
			return SoundEffect_t::MAGICAL_RANGE_ATK;
		}
		default: {
			return SoundEffect_t::SILENCE;
		}
	}

	return SoundEffect_t::SILENCE;
}

SoundEffect_t Player::getHitSoundEffect() const {
	// Distance sound effects
	const auto &tool = getWeapon();
	if (tool == nullptr) {
		return SoundEffect_t::SILENCE;
	}

	switch (const auto &it = Item::items[tool->getID()]; it.weaponType) {
		case WEAPON_AMMO: {
			if (it.ammoType == AMMO_BOLT) {
				return SoundEffect_t::DIST_ATK_CROSSBOW_SHOT;
			}
			if (it.ammoType == AMMO_ARROW) {
				if (it.shootType == CONST_ANI_BURSTARROW) {
					return SoundEffect_t::BURST_ARROW_EFFECT;
				}
				if (it.shootType == CONST_ANI_DIAMONDARROW) {
					return SoundEffect_t::DIAMOND_ARROW_EFFECT;
				}
			} else {
				return SoundEffect_t::DIST_ATK_THROW_SHOT;
			}
		}
		case WEAPON_DISTANCE: {
			if (tool->getAmmoType() == AMMO_BOLT) {
				return SoundEffect_t::DIST_ATK_CROSSBOW_SHOT;
			}
			if (tool->getAmmoType() == AMMO_ARROW) {
				return SoundEffect_t::DIST_ATK_BOW_SHOT;
			}
			return SoundEffect_t::DIST_ATK_THROW_SHOT;
		}
		case WEAPON_WAND: {
			// Separate between wand and rod here
			// return SoundEffect_t::DIST_ATK_ROD_SHOT;
			return SoundEffect_t::DIST_ATK_WAND_SHOT;
		}
		default: {
			return SoundEffect_t::SILENCE;
		}
	} // switch

	return SoundEffect_t::SILENCE;
}

// event methods

void Player::onUpdateTileItem(const std::shared_ptr<Tile> &updateTile, const Position &pos, const std::shared_ptr<Item> &oldItem, const ItemType &oldType, const std::shared_ptr<Item> &newItem, const ItemType &newType) {
	Creature::onUpdateTileItem(updateTile, pos, oldItem, oldType, newItem, newType);

	if (oldItem != newItem) {
		onRemoveTileItem(updateTile, pos, oldType, oldItem);
	}

	if (tradeState != TRADE_TRANSFER) {
		if (tradeItem && oldItem == tradeItem) {
			g_game().internalCloseTrade(getPlayer());
		}
	}
}

void Player::onRemoveTileItem(const std::shared_ptr<Tile> &fromTile, const Position &pos, const ItemType &iType, const std::shared_ptr<Item> &item) {
	Creature::onRemoveTileItem(fromTile, pos, iType, item);

	if (tradeState != TRADE_TRANSFER) {
		checkTradeState(item);

		if (tradeItem) {
			const auto &container = item->getContainer();
			if (container && container->isHoldingItem(tradeItem)) {
				g_game().internalCloseTrade(static_self_cast<Player>());
			}
		}
	}
}

void Player::onCreatureAppear(const std::shared_ptr<Creature> &creature, bool isLogin) {
	Creature::onCreatureAppear(creature, isLogin);

	if (isLogin && creature == getPlayer()) {
		onEquipInventory();

		// Refresh bosstiary tracker onLogin
		refreshCyclopediaMonsterTracker(true);
		// Refresh bestiary tracker onLogin
		refreshCyclopediaMonsterTracker(false);

		for (const auto &condition : storedConditionList) {
			addCondition(condition);
		}
		storedConditionList.clear();

		updateRegeneration();

		const auto &bed = g_game().getBedBySleeper(guid);
		if (bed) {
			bed->wakeUp(static_self_cast<Player>());
		}

		auto version = client && client->oldProtocol ? getProtocolVersion() : CLIENT_VERSION;
		const auto* protocolProfile = client ? client->getProtocolProfile() : nullptr;
		if (protocolProfile
		    && (protocolProfile->assetSignatures.dat != 0 || protocolProfile->assetSignatures.spr != 0 || protocolProfile->assetSignatures.pic != 0)) {
			g_logger().info(
				"{} has logged in. (Protocol: {}, Profile: {}, Assets: dat=0x{:08X} spr=0x{:08X} pic=0x{:08X})",
				name,
				version,
				protocolProfile->name,
				protocolProfile->assetSignatures.dat,
				protocolProfile->assetSignatures.spr,
				protocolProfile->assetSignatures.pic
			);
		} else if (protocolProfile) {
			g_logger().info("{} has logged in. (Protocol: {}, Profile: {})", name, version, protocolProfile->name);
		} else {
			g_logger().info("{} has logged in. (Protocol: {})", name, version);
		}

		std::string livestreamPassword;
		if (auto passwordValue = kv()->scoped("livestream-system")->get("password")) {
			livestreamPassword = passwordValue->get<std::string>();
		}

		std::string livestreamDescription;
		if (auto descriptionValue = kv()->scoped("livestream-system")->get("description")) {
			livestreamDescription = descriptionValue->get<std::string>();
		}

		uint32_t livestreamRecord = 0;
		if (auto recordValue = kv()->scoped("livestream-system")->get("live-record")) {
			const auto rawRecord = recordValue->getNumber();
			if (rawRecord > 0) {
				livestreamRecord = static_cast<uint32_t>(std::min<double>(rawRecord, std::numeric_limits<uint32_t>::max()));
			}
		}
		g_livestream().setInitialState(static_self_cast<Player>(), livestreamPassword, livestreamDescription, livestreamRecord);

		if (guild) {
			guild->addMember(static_self_cast<Player>());
		}

		int32_t offlineTime;
		if (getLastLogout() != 0) {
			// Not counting more than 21 days to prevent overflow when multiplying with 1000 (for milliseconds).
			offlineTime = std::min<int32_t>(time(nullptr) - getLastLogout(), 86400 * 21);
		} else {
			offlineTime = 0;
		}

		for (const auto &condition : getMuteConditions()) {
			condition->setTicks(condition->getTicks() - (offlineTime * 1000));
			if (condition->getTicks() <= 0) {
				removeCondition(condition);
			}
		}

		g_game().checkPlayersRecord();
		if (getLevel() < g_configManager().getNumber(ADVENTURERSBLESSING_LEVEL) && getVocationId() > VOCATION_NONE) {
			for (uint8_t i = 2; i <= 6; i++) {
				if (!hasBlessing(i)) {
					addBlessing(i, 1);
				}
			}
			sendBlessStatus();
		}

		if (getCurrentMount() != 0) {
			toggleMount(true);
		}

		g_game().changePlayerSpeed(static_self_cast<Player>(), 0);
	}
}

void Player::onRemoveCreature(const std::shared_ptr<Creature> &creature, bool isLogout) {
	Creature::onRemoveCreature(creature, isLogout);

	if (const auto &player = getPlayer(); player == creature) {
		if (isLogout) {
			onDeEquipInventory();

			if (m_party) {
				m_party->leaveParty(player, true);
			}
			if (guild) {
				guild->removeMember(player);
			}

			if (isDead()) {
				loginPosition = getTemplePosition();
			} else {
				loginPosition = getPosition();
			}
			lastLogout = time(nullptr);
			g_logger().info("{} has logged out", getName());
			g_chat().removeUserFromAllChannels(player);
			clearPartyInvitations();
		}

		if (eventWalk != 0) {
			setFollowCreature(nullptr);
		}

		if (tradePartner) {
			g_game().internalCloseTrade(player);
		}

		closeShopWindow();

		g_saveManager().savePlayer(player);
	}

	if (creature == shopOwner) {
		setShopOwner(nullptr);
		sendCloseShop();
	}
}

void Player::onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &newTile, const Position &newPos, const std::shared_ptr<Tile> &oldTile, const Position &oldPos, bool teleport) {
	Creature::onCreatureMove(creature, newTile, newPos, oldTile, oldPos, teleport);

	const auto &followCreature = getFollowCreature();
	if (hasFollowPath && (creature == followCreature || (creature.get() == this && followCreature))) {
		isUpdatingPath = false;
		updateCreatureWalk();
	}

	if (shopOwner && (creature == shopOwner || creature.get() == this) && !shopOwner->canInteract(getPosition()) && closeShopWindow()
	    && creature.get() != this) {
		return;
	}

	if (creature != getPlayer()) {
		return;
	}

	if (!teleport && oldPos.z == newPos.z) {
		updateParalyzeWalkExhaust();
	}

	if (tradeState != TRADE_TRANSFER) {
		// check if we should close trade
		if (tradeItem && !Position::areInRange<1, 1, 0>(tradeItem->getPosition(), getPosition())) {
			g_game().internalCloseTrade(getPlayer());
		}

		if (tradePartner && !Position::areInRange<2, 2, 0>(tradePartner->getPosition(), getPosition())) {
			g_game().internalCloseTrade(getPlayer());
		}
	}

	// close modal windows
	if (!modalWindows.empty()) {
		// TODO: This shouldn't be hardcoded
		for (const uint32_t modalWindowId : modalWindows) {
			if (modalWindowId == std::numeric_limits<uint32_t>::max()) {
				sendTextMessage(MESSAGE_EVENT_ADVANCE, "Offline training aborted.");
				break;
			}
		}
		modalWindows.clear();
	}

	// leave market
	if (inMarket) {
		inMarket = false;
	}

	if (m_party) {
		m_party->updateSharedExperience();
		m_party->updatePlayerStatus(getPlayer(), oldPos, newPos);
	}

	if (teleport || oldPos.z != newPos.z) {
		int32_t ticks = g_configManager().getNumber(STAIRHOP_DELAY);
		if (ticks > 0) {
			if (const auto &condition = Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_PACIFIED, ticks, 0)) {
				addCondition(condition);
			}
		}
	}
}

void Player::onEquipInventory() {
	for (int32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_LAST; ++slot) {
		const auto &item = inventory[slot];
		if (item) {
			item->startDecaying();
			g_moveEvents().onPlayerEquip(getPlayer(), item, static_cast<Slots_t>(slot), false);
		}
	}
}

void Player::onDeEquipInventory() {
	for (int32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_LAST; ++slot) {
		const auto &item = inventory[slot];
		if (item) {
			if (g_moveEvents().onPlayerDeEquip(getPlayer(), item, static_cast<Slots_t>(slot)) == 0) {
				continue;
			}
		}
	}
}

void Player::onAttackedCreatureDisappear(bool isLogout) {
	sendCancelTarget();

	if (!isLogout) {
		sendTextMessage(MESSAGE_FAILURE, "Target lost.");
	}
}

void Player::onFollowCreatureDisappear(bool isLogout) {
	sendCancelTarget();

	if (!isLogout) {
		sendTextMessage(MESSAGE_FAILURE, "Target lost.");
	}
}

// Container
void Player::onAddContainerItem(const std::shared_ptr<Item> &item) {
	checkTradeState(item);
}

void Player::onUpdateContainerItem(const std::shared_ptr<Container> &container, const std::shared_ptr<Item> &oldItem, const std::shared_ptr<Item> &newItem) {
	if (oldItem != newItem) {
		onRemoveContainerItem(container, oldItem);
	}

	if (tradeState != TRADE_TRANSFER) {
		checkTradeState(oldItem);
	}
}

void Player::onRemoveContainerItem(const std::shared_ptr<Container> &container, const std::shared_ptr<Item> &item) {
	if (tradeState != TRADE_TRANSFER) {
		checkTradeState(item);

		if (tradeItem) {
			if (tradeItem->getParent() != container && container->isHoldingItem(tradeItem)) {
				g_game().internalCloseTrade(static_self_cast<Player>());
			}
		}
	}
}

void Player::onCloseContainer(const std::shared_ptr<Container> &container) {
	if (!client) {
		return;
	}

	for (const auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container == container) {
			client->sendCloseContainer(containerId);
		}
	}
}

void Player::onSendContainer(const std::shared_ptr<Container> &container) {
	if (!client || !container) {
		return;
	}

	const bool hasParent = container->hasParent();
	for (const auto &[containerId, containerInfo] : openContainers) {
		if (containerInfo.container == container) {
			client->sendContainer(containerId, container, hasParent, containerInfo.index);
		}
	}
}

// close container and its child containers

void Player::autoCloseContainers(const std::shared_ptr<Container> &container) {
	std::vector<uint32_t> closeList;
	for (const auto &[containerId, containerInfo] : openContainers) {
		auto tmpContainer = containerInfo.container;
		while (tmpContainer) {
			if (tmpContainer->isRemoved() || tmpContainer == container) {
				closeList.emplace_back(containerId);
				break;
			}

			tmpContainer = std::dynamic_pointer_cast<Container>(tmpContainer->getParent());
		}
	}

	for (const uint32_t containerId : closeList) {
		closeContainer(containerId);
		if (client) {
			client->sendCloseContainer(containerId);
		}
	}
}

// inventory
// inventory

void Player::onUpdateInventoryItem(const std::shared_ptr<Item> &oldItem, const std::shared_ptr<Item> &newItem) {
	if (oldItem != newItem) {
		onRemoveInventoryItem(oldItem);
	}

	if (tradeState != TRADE_TRANSFER) {
		checkTradeState(oldItem);
	}
}

void Player::onRemoveInventoryItem(const std::shared_ptr<Item> &item) {
	if (tradeState != TRADE_TRANSFER) {
		checkTradeState(item);

		if (tradeItem) {
			const auto &container = item->getContainer();
			if (container && container->isHoldingItem(tradeItem)) {
				g_game().internalCloseTrade(static_self_cast<Player>());
			}
		}
	}

	checkLootContainers(item->getContainer());
}

uint64_t Player::getItemCustomPrice(uint16_t itemId, bool buyPrice) const {
	auto it = itemPriceMap.find(itemId);
	if (it != itemPriceMap.end()) {
		return it->second;
	}

	const std::map<uint16_t, uint64_t> itemMap { { itemId, 1 } };
	return g_game().getItemMarketPrice(itemMap, buyPrice);
}

uint32_t Player::getFreeBackpackSlots() const {
	const auto &backpack = getBackpack();
	if (!backpack) {
		return 0;
	}

	const auto counter = std::max<uint32_t>(0, backpack->getFreeSlots());

	return counter;
}

bool Player::canAutoWalk(const Position &toPosition, const std::function<void()> &function, uint32_t delay) {
	if (!Position::areInRange<1, 1>(getPosition(), toPosition)) {
		// Check if can walk to the toPosition and send event to use function
		std::vector<Direction> listDir;
		if (getPathTo(toPosition, listDir, 0, 1, true, true)) {
			if (!g_game().queuePlayerAutoWalk(getID(), std::move(listDir))) {
				return true;
			}
			const auto &task = createPlayerTask(delay, function, __FUNCTION__);
			setNextWalkActionTask(task);
			return true;
		} else {
			sendCancelMessage(RETURNVALUE_THEREISNOWAY);
			return true;
		}
	}
	return false;
}

void Player::sendMessageDialog(const std::string &message, ShowMessageDialogType messageType) const {
	if (client) {
		client->sendMessageDialog(message, messageType);
	}
}

// Account
// Account

bool Player::setAccount(uint32_t accountId) {
	if (account) {
		g_logger().warn("Account was already set!");
		return true;
	}

	account = std::make_shared<Account>(accountId);
	return AccountErrors_t::Ok == account->load();
}

uint8_t Player::getAccountType() const {
	return account ? account->getAccountType() : AccountType::ACCOUNT_TYPE_NORMAL;
}

uint32_t Player::getAccountId() const {
	return account ? account->getID() : 0;
}

std::shared_ptr<Account> Player::getAccount() const {
	return account;
}

// Prey system

void Player::initializePrey() {
	if (preys.empty()) {
		for (uint8_t slotId = PreySlot_First; slotId <= PreySlot_Last; slotId++) {
			auto slot = std::make_unique<PreySlot>(static_cast<PreySlot_t>(slotId));
			if (!g_configManager().getBoolean(PREY_ENABLED)) {
				slot->state = PreyDataState_Inactive;
			} else if (slot->id == PreySlot_Three && !g_configManager().getBoolean(PREY_FREE_THIRD_SLOT)) {
				slot->state = PreyDataState_Locked;
			} else if (slot->id == PreySlot_Two && !isPremium()) {
				slot->state = PreyDataState_Locked;
			} else {
				slot->state = PreyDataState_Selection;
				slot->reloadMonsterGrid(getPreyBlackList(), getLevel());
			}

			setPreySlotClass(slot);
		}
	}
}

void Player::removePreySlotById(PreySlot_t slotid) {
	const auto it = std::ranges::remove_if(preys, [slotid](const auto &preyIt) {
						return preyIt->id == slotid;
					}).begin();

	preys.erase(it, preys.end());
}

/*******************************************************************************
 * Hazard system
 ******************************************************************************/

void Player::setBossPoints(uint32_t amount) {
	bossPoints = amount;
}

void Player::addBossPoints(uint32_t amount) {
	bossPoints += amount;
}

void Player::removeBossPoints(uint32_t amount) {
	bossPoints = std::max<uint32_t>(0, bossPoints - amount);
}

uint32_t Player::getBossPoints() const {
	return bossPoints;
}

void Player::sendBosstiaryCooldownTimer() const {
	if (client) {
		client->sendBosstiaryCooldownTimer();
	}
}

void Player::setSlotBossId(uint8_t slotId, uint32_t bossId) {
	if (slotId == 1) {
		bossIdSlotOne = bossId;
	} else {
		bossIdSlotTwo = bossId;
	}
	if (client) {
		client->parseSendBosstiarySlots();
	}
}

uint32_t Player::getSlotBossId(uint8_t slotId) const {
	if (slotId == 1) {
		return bossIdSlotOne;
	} else {
		return bossIdSlotTwo;
	}
}

void Player::addRemoveTime() {
	bossRemoveTimes = bossRemoveTimes + 1;
}

void Player::setRemoveBossTime(uint8_t newRemoveTimes) {
	bossRemoveTimes = newRemoveTimes;
}

uint8_t Player::getRemoveTimes() const {
	return bossRemoveTimes;
}

void Player::sendMonsterPodiumWindow(const std::shared_ptr<Item> &podium, const Position &position, uint16_t itemId, uint8_t stackpos) const {
	if (client) {
		client->sendMonsterPodiumWindow(podium, position, itemId, stackpos);
	}
}

void Player::sendBosstiaryEntryChanged(uint32_t bossid) const {
	if (client) {
		client->sendBosstiaryEntryChanged(bossid);
	}
}

void Player::sendInventoryImbuements(const std::map<Slots_t, std::shared_ptr<Item>> &items) const {
	if (client) {
		client->sendInventoryImbuements(items);
	}
}

/*******************************************************************************
 * Interfaces
 ******************************************************************************/

// Wheel interface
PlayerWheel &Player::wheel() {
	return m_wheelPlayer;
}

const PlayerWheel &Player::wheel() const {
	return m_wheelPlayer;
}

// Achievement interface
PlayerAchievement &Player::achiev() {
	return m_playerAchievement;
}

const PlayerAchievement &Player::achiev() const {
	return m_playerAchievement;
}

// Badge interface
PlayerBadge &Player::badge() {
	return m_playerBadge;
}

const PlayerBadge &Player::badge() const {
	return m_playerBadge;
}

// Title interface
PlayerTitle &Player::title() {
	return m_playerTitle;
}

const PlayerTitle &Player::title() const {
	return m_playerTitle;
}

// Cyclopedia
PlayerCyclopedia &Player::cyclopedia() {
	return m_playerCyclopedia;
}

const PlayerCyclopedia &Player::cyclopedia() const {
	return m_playerCyclopedia;
}

// Forge history interface
PlayerForgeHistory &Player::forgeHistory() {
	return m_forgeHistoryPlayer;
}

const PlayerForgeHistory &Player::forgeHistory() const {
	return m_forgeHistoryPlayer;
}

// VIP interface
PlayerVIP &Player::vip() {
	return m_playerVIP;
}

const PlayerVIP &Player::vip() const {
	return m_playerVIP;
}

// Animus Mastery interface
AnimusMastery &Player::animusMastery() {
	return m_animusMastery;
}

const AnimusMastery &Player::animusMastery() const {
	return m_animusMastery;
}

// Attached Effects interface
PlayerAttachedEffects &Player::attachedEffects() {
	return m_playerAttachedEffects;
}

const PlayerAttachedEffects &Player::attachedEffects() const {
	return m_playerAttachedEffects;
}

// Storage interface
PlayerStorage &Player::storage() {
	return m_storage;
}

const PlayerStorage &Player::storage() const {
	return m_storage;
}

// Weapon Proficiency interface
WeaponProficiency &Player::weaponProficiency() {
	return m_weaponProficiency;
}

const WeaponProficiency &Player::weaponProficiency() const {
	return m_weaponProficiency;
}

void Player::sendLootMessage(const std::string &message) const {
	const auto &party = getParty();
	if (!party) {
		sendTextMessage(MESSAGE_LOOT, message);
		return;
	}

	if (const auto &partyLeader = party->getLeader()) {
		partyLeader->sendTextMessage(MESSAGE_LOOT, message);
	}
	for (const auto &partyMember : party->getMembers()) {
		if (partyMember) {
			partyMember->sendTextMessage(MESSAGE_LOOT, message);
		}
	}
}

std::shared_ptr<Container> Player::getLootPouch() {
	// Allow players with CM access or higher have the loot pouch anywhere
	const auto &parentItem = getParent() ? getParent()->getItem() : nullptr;
	if (isPlayerGroup() && parentItem && parentItem->getID() != ITEM_STORE_INBOX) {
		return nullptr;
	}

	const auto &inventoryItems = getInventoryItemsFromId(ITEM_GOLD_POUCH);
	if (inventoryItems.empty()) {
		return nullptr;
	}
	const auto &containerItem = inventoryItems.front();
	if (!containerItem) {
		return nullptr;
	}
	const auto &container = containerItem->getContainer();
	if (!container) {
		return nullptr;
	}

	return container;
}

std::shared_ptr<Container> Player::getStoreInbox() const {
	const auto &thing = getThing(CONST_SLOT_STORE_INBOX);
	if (!thing) {
		return nullptr;
	}

	const auto &storeInbox = thing->getContainer();
	return storeInbox ? storeInbox : nullptr;
}

bool Player::hasPermittedConditionInPZ() const {
	static const std::unordered_set<ConditionType_t> allowedConditions = {
		CONDITION_ENERGY,
		CONDITION_FIRE,
		CONDITION_POISON,
		CONDITION_BLEEDING,
		CONDITION_AGONY,
		CONDITION_CURSED,
		CONDITION_DAZZLED
	};

	bool hasPermittedCondition = false;
	for (const auto &condition : allowedConditions) {
		if (!condition) {
			continue;
		}

		if (getCondition(condition)) {
			hasPermittedCondition = true;
			break;
		}
	}

	return hasPermittedCondition;
}

uint16_t Player::getDodgeChance() const {
	const auto &playerArmor = getInventoryItem(CONST_SLOT_ARMOR);
	const auto wheelDodge = m_wheelPlayer.getStat(WheelStat_t::DODGE);
	if (!playerArmor || playerArmor->getTier() == 0) {
		return wheelDodge;
	}

	auto chance = static_cast<uint16_t>(playerArmor->getDodgeChance() * 100);
	const auto &playerBoots = getInventoryItem(CONST_SLOT_FEET);
	if (playerBoots && playerBoots->getTier() > 0) {
		double amplificationChance = playerBoots->getAmplificationChance() / 100.0;
		double_t amplValue = chance * amplificationChance;
		chance += static_cast<uint16_t>(amplValue);
	}

	chance += wheelDodge;

	return chance;
}

uint8_t Player::isRandomMounted() const {
	return randomMount;
}

void Player::setRandomMount(uint8_t isMountRandomized) {
	randomMount = isMountRandomized;
}

void Player::sendFYIBox(const std::string &message) const {
	if (client) {
		client->sendFYIBox(message);
	}
}

void Player::parseBestiarySendRaces() const {
	if (client) {
		client->parseBestiarySendRaces();
	}
}

void Player::sendBestiaryCharms() const {
	if (client) {
		client->sendBestiaryCharms();
	}
}

void Player::addBestiaryKillCount(uint16_t raceid, uint32_t amount) {
	const uint32_t oldCount = getBestiaryKillCount(raceid);
	const uint32_t key = STORAGEVALUE_BESTIARYKILLCOUNT + raceid;
	addStorageValue(key, static_cast<int32_t>(oldCount + amount), true);
}

uint32_t Player::getBestiaryKillCount(uint16_t raceid) const {
	const uint32_t key = STORAGEVALUE_BESTIARYKILLCOUNT + raceid;
	const auto value = getStorageValue(key);
	return value > 0 ? static_cast<uint32_t>(value) : 0;
}

void Player::setGUID(uint32_t newGuid) {
	this->guid = newGuid;
}

uint32_t Player::getGUID() const {
	return guid;
}

bool Player::canSeeInvisibility() const {
	return hasFlag(PlayerFlags_t::CanSenseInvisibility) || group->access;
}

void Player::checkAndShowBlessingMessage() {
	auto adventurerBlessingLevel = g_configManager().getNumber(ADVENTURERSBLESSING_LEVEL);
	auto willNotLoseBless = getLevel() < adventurerBlessingLevel && getVocationId() > VOCATION_NONE;
	std::string bless = getBlessingsName();
	std::ostringstream blessOutput;

	if (willNotLoseBless) {
		auto addedBless = false;
		for (uint8_t i = 2; i <= 6; i++) {
			if (!hasBlessing(i)) {
				addBlessing(i, 1);
				addedBless = true;
			}
		}
		sendBlessStatus();
		if (addedBless) {
			blessOutput << fmt::format("You have received adventurer's blessings for being level lower than {}!\nYou are still blessed with {}", adventurerBlessingLevel, bless);
		}
	} else {
		bless.empty() ? blessOutput << "You lost all your blessings." : blessOutput << "You are still blessed with " << bless;
	}

	if (!blessOutput.str().empty()) {
		sendTextMessage(MESSAGE_EVENT_ADVANCE, blessOutput.str());
	}
}

bool Player::canSpeakWithHireling(uint8_t speechbubble) {
	const auto &playerTile = getTile();
	const auto &house = playerTile ? playerTile->getHouse() : nullptr;
	if (speechbubble == SPEECHBUBBLE_HIRELING && (!house || house->getHouseAccessLevel(static_self_cast<Player>()) == HOUSE_NOT_INVITED)) {
		return false;
	}

	return true;
}

uint16_t Player::getPlayerVocationEnum() const {
	const auto &playerVocation = getVocation();
	if (!playerVocation) {
		return Vocation_t::VOCATION_NONE;
	}

	const int cipTibiaId = playerVocation->getClientId();
	if (cipTibiaId == 1 || cipTibiaId == 11) {
		return Vocation_t::VOCATION_KNIGHT_CIP; // Knight
	} else if (cipTibiaId == 2 || cipTibiaId == 12) {
		return Vocation_t::VOCATION_PALADIN_CIP; // Paladin
	} else if (cipTibiaId == 3 || cipTibiaId == 13) {
		return Vocation_t::VOCATION_SORCERER_CIP; // Sorcerer
	} else if (cipTibiaId == 4 || cipTibiaId == 14) {
		return Vocation_t::VOCATION_DRUID_CIP; // Druid
	} else if (cipTibiaId == 5 || cipTibiaId == 15) {
		return Vocation_t::VOCATION_MONK_CIP; // Monk
	}

	return Vocation_t::VOCATION_NONE;
}

BidErrorMessage Player::canBidHouse(uint32_t houseId) {
	using enum BidErrorMessage;
	const auto house = g_game().map.houses.getHouseByClientId(houseId);
	if (!house) {
		return Internal;
	}

	if (getPlayerVocationEnum() == Vocation_t::VOCATION_NONE) {
		return Rookgaard;
	}

	if (!isPremium()) {
		return Premium;
	}

	if (getAccount()->getHouseBidId() != 0) {
		return OnlyOneBid;
	}

	if (getBankBalance() < (house->getRent() + house->getHighestBid())) {
		return NotEnoughMoney;
	}

	if (house->isGuildhall()) {
		if (getGuildRank() && getGuildRank()->level != 3) {
			return Guildhall;
		}

		if (getGuild() && getGuild()->getBankBalance() < (house->getRent() + house->getHighestBid())) {
			return NotEnoughGuildMoney;
		}
	}

	return NoError;
}

TransferErrorMessage Player::canTransferHouse(uint32_t houseId, uint32_t newOwnerGUID) {
	using enum TransferErrorMessage;
	const auto house = g_game().map.houses.getHouseByClientId(houseId);
	if (!house) {
		return Internal;
	}

	if (getGUID() != house->getOwner()) {
		return NotHouseOwner;
	}

	if (getGUID() == newOwnerGUID) {
		return AlreadyTheOwner;
	}

	const auto newOwner = g_game().getPlayerByGUID(newOwnerGUID, true);
	if (!newOwner) {
		return CharacterNotExist;
	}

	if (newOwner->getPlayerVocationEnum() == Vocation_t::VOCATION_NONE) {
		return Rookgaard;
	}

	if (!newOwner->isPremium()) {
		return Premium;
	}

	if (newOwner->getAccount()->getHouseBidId() != 0) {
		return OnlyOneBid;
	}

	return Success;
}

AcceptTransferErrorMessage Player::canAcceptTransferHouse(uint32_t houseId) {
	using enum AcceptTransferErrorMessage;
	const auto house = g_game().map.houses.getHouseByClientId(houseId);
	if (!house) {
		return Internal;
	}

	if (getGUID() != house->getBidder()) {
		return NotNewOwner;
	}

	if (!isPremium()) {
		return Premium;
	}

	if (getAccount()->getHouseBidId() != 0) {
		return AlreadyBid;
	}

	if (getPlayerVocationEnum() == Vocation_t::VOCATION_NONE) {
		return Rookgaard;
	}

	if (getBankBalance() < (house->getRent() + house->getInternalBid())) {
		return Frozen;
	}

	if (house->getTransferStatus()) {
		return AlreadyAccepted;
	}

	return Success;
}

bool Player::isFirstOnStack() const {
	const auto &playerTile = getTile();
	if (!playerTile) {
		return false;
	}

	const auto &bottomCreature = playerTile->getBottomCreature();
	const auto &bottomPlayer = bottomCreature ? bottomCreature->getPlayer() : nullptr;
	if (!bottomPlayer) {
		return false;
	}

	if (bottomPlayer->isInGhostMode()) {
		return true;
	}

	if (hasCondition(CONDITION_SPELLCOOLDOWN)) {
		return false;
	}

	return this == bottomPlayer.get();
}

void Player::resetOldCharms() {
	const auto &bestiaryList = g_game().getBestiaryList();
	const auto &charmList = g_game().getCharmList();
	uint16_t unlockedCharms = 0;
	for (const auto &charm : charmList) {
		if (g_iobestiary().hasCharmUnlockedRuneBit(charm, getUnlockedRunesBit())) {
			++unlockedCharms;
		}
	}

	uint16_t totalRefund = 0;
	for (const auto &[raceId, monsterName] : bestiaryList) {
		const auto &mtype = g_monsters().getMonsterType(monsterName);
		if (mtype && getBestiaryKillCount(raceId) >= mtype->info.bestiaryToUnlock) {
			totalRefund += mtype->info.bestiaryCharmsPoints;
			unlockedCharms++;
		}
	}

	bool unlockedAllCharms = unlockedCharms == 19;
	if (unlockedAllCharms) {
		totalRefund += 17400;
		g_logger().info("Player: {}, has all charms unlocked. Bonus points: 17400", getName());
	}

	uint32_t myCharms = getCharmPoints();
	totalRefund += myCharms;

	setMaxCharmPoints(totalRefund);
	setCharmPoints(totalRefund);

	g_logger().info("Player: {}, recalculated charm points based on unlocked bestiary: {}", getName(), totalRefund);
}

std::array<SkillsEquipment, SKILL_LAST + 1> Player::getSkillsEquipment() const {
	std::array<SkillsEquipment, SKILL_LAST + 1> skillsEquipment = {};
	for (uint16_t skill = SKILL_FIRST; skill <= SKILL_LAST; skill++) {
		SkillsEquipment skillEquipment = {};

		for (uint32_t slot = CONST_SLOT_FIRST; slot <= CONST_SLOT_AMMO; ++slot) {
			const auto slotType = static_cast<Slots_t>(slot);
			const auto &item = getInventoryItem(slotType);
			if (!item) {
				continue;
			}

			const ItemType &itemType = Item::items[item->getID()];
			if (itemType.abilities) {
				skillEquipment.equipment += itemType.abilities->skills[skill] / 10000.0;
			}

			skillEquipment.imbuement += getItemImbuementSkillEquipment(item, skill);
		}

		skillsEquipment[skill] = skillEquipment;
	}

	return skillsEquipment;
}

const BaseCritical &Player::getBaseCritical() const {
	return baseCritical;
}

Virtue_t Player::getVirtue() const {
	return virtue;
}

bool Player::hasVirtuePartyBonus(Vocation_t vocation) const {
	return getVirtuePartyBonusPercent(vocation) != 0;
}

uint8_t Player::getVirtuePartyBonusPercent(Vocation_t vocation) const {
	uint8_t bonusPercent;
	switch (vocation) {
		case VOCATION_KNIGHT_CIP:
			bonusPercent = 3;
			break;
		case VOCATION_PALADIN_CIP:
		case VOCATION_SORCERER_CIP:
			bonusPercent = 6;
			break;
		case VOCATION_DRUID_CIP:
			bonusPercent = 12;
			break;
		default:
			return 0;
	}

	const auto &party = getParty();
	if (!party) {
		return 0;
	}

	// Guiding Presence raises the passive percentages by a third (3/6/6/12 to 4/8/8/16). Monks do not stack:
	// the strongest eligible Monk source decides the value.
	const uint8_t guidingPresencePercent = bonusPercent * 4 / 3;
	bool hasBonus = false;
	const auto playerVocation = getPlayerVocationEnum();
	if (playerVocation == vocation) {
		for (const auto &member : party->getPlayers()) {
			if (isEligiblePartyMember(*this, member)
			    && member->getPlayerVocationEnum() == VOCATION_MONK_CIP
			    && member->getVirtue() != Virtue_t::None
			    && isInGameWindow(*member, *this)) {
				if (member->wheel().getInstant(WheelInstant_t::GUIDING_PRESENCE)) {
					return guidingPresencePercent;
				}
				hasBonus = true;
			}
		}
		return hasBonus ? bonusPercent : 0;
	}

	if (playerVocation != VOCATION_MONK_CIP || getVirtue() == Virtue_t::None || !hasCondition(CONDITION_SERENE)) {
		return 0;
	}

	for (const auto &member : party->getPlayers()) {
		if (isVisiblePartyMember(*this, member) && member->getPlayerVocationEnum() == vocation) {
			if (wheel().getInstant(WheelInstant_t::GUIDING_PRESENCE)) {
				return guidingPresencePercent;
			}
			hasBonus = true;
		}
	}
	return hasBonus ? bonusPercent : 0;
}

void Player::setVirtue(Virtue_t newVirtue) {
	uint16_t spellId = 0;
	switch (newVirtue) {
		case Virtue_t::Harmony:
			spellId = 274;
			break;
		case Virtue_t::Justice:
			spellId = 275;
			break;
		case Virtue_t::Sustain:
			spellId = 276;
			break;
		case Virtue_t::None:
			break;
	}

	if (spellId != 0) {
		updateStance(spellId, false, true, true);
		return;
	}

	const auto standard = activeStances.find(StanceSlot_t::Standard);
	if (standard == activeStances.end() || standard->second < 274 || standard->second > 276) {
		return;
	}

	activeStances.erase(standard);
	refreshStanceState(true);
}

bool Player::toggleStance(uint16_t spellId) {
	return updateStance(spellId, true, true, true);
}

ElementalSpellCastSnapshot Player::createElementalSpellCastSnapshot(CombatType_t intrinsicType) const {
	ElementalSpellCastSnapshot snapshot;
	snapshot.intrinsicType = intrinsicType;
	snapshot.resolvedType = intrinsicType;
	snapshot.stateRevision = elementalStanceRevision;

	if (intrinsicType == COMBAT_NONE || getPlayerVocationEnum() != VOCATION_SORCERER_CIP) {
		return snapshot;
	}

	const auto stance = activeStances.find(StanceSlot_t::Elemental);
	if (stance == activeStances.end()) {
		return snapshot;
	}

	const auto stanceType = getElementalStanceType(stance->second);
	if (stanceType == COMBAT_NONE) {
		return snapshot;
	}

	if (intrinsicType == stanceType) {
		snapshot.stanceSpellId = stance->second;
	} else if (pendingElementalSpell == stanceType) {
		snapshot.stanceSpellId = stance->second;
		snapshot.resolvedType = stanceType;
		snapshot.converted = true;
	} else {
		return snapshot;
	}

	applyElementalStanceBonuses(snapshot);
	return snapshot;
}

void Player::applyElementalStanceBonuses(ElementalSpellCastSnapshot &snapshot) const {
	const uint8_t lordOfDestructionStage = wheel().getStage(WheelStage_t::DRAIN_BODY);
	const int32_t elementalBonus = getLordOfDestructionElementalBonus(lordOfDestructionStage);
	const int32_t decayBonus = getLordOfDestructionDecayBonus(lordOfDestructionStage);

	switch (snapshot.stanceSpellId) {
		case MASTER_OF_FLAMES_SPELL_ID:
			snapshot.damageMultiplier = 4 + elementalBonus;
			break;
		case MASTER_OF_THUNDER_SPELL_ID:
			snapshot.criticalChance = (4 + elementalBonus) * 100;
			break;
		case MASTER_OF_DECAY_SPELL_ID:
			snapshot.criticalDamage = 3000 + decayBonus;
			break;
		default:
			break;
	}
}

void Player::commitElementalSpellCast(const ElementalSpellCastSnapshot &snapshot) {
	if (snapshot.stanceSpellId == 0 || snapshot.stateRevision != elementalStanceRevision) {
		return;
	}

	const auto stance = activeStances.find(StanceSlot_t::Elemental);
	if (stance == activeStances.end() || stance->second != snapshot.stanceSpellId) {
		return;
	}

	const auto stanceType = getElementalStanceType(stance->second);
	if (stanceType == COMBAT_NONE || snapshot.resolvedType != stanceType) {
		return;
	}

	if (snapshot.converted) {
		if (pendingElementalSpell != stanceType) {
			return;
		}
		pendingElementalSpell = COMBAT_NONE;
	} else {
		if (snapshot.intrinsicType != stanceType) {
			return;
		}
		pendingElementalSpell = stanceType;
	}

	++elementalStanceRevision;
}

void Player::clearPendingElementalSpell() {
	pendingElementalSpell = COMBAT_NONE;
	++elementalStanceRevision;
}

bool Player::updateStance(uint16_t spellId, bool toggle, bool notifyClient, bool replaceSlot) {
	const auto &spell = g_spells().getInstantSpellById(spellId);
	if (!spell || spell->getStanceSlot() == StanceSlot_t::None) {
		return false;
	}

	const auto &vocMap = spell->getVocMap();
	if (!vocMap.empty() && !vocMap.contains(getVocationId())) {
		return false;
	}

	const auto slot = spell->getStanceSlot();
	const auto current = activeStances.find(slot);
	if (current != activeStances.end()) {
		if (current->second == spellId) {
			if (!toggle) {
				return true;
			}
			if (slot == StanceSlot_t::Elemental) {
				clearPendingElementalSpell();
			}
			activeStances.erase(current);
			refreshStanceState(notifyClient);
			return true;
		}

		if (!replaceSlot) {
			return false;
		}
	}

	if (slot == StanceSlot_t::Elemental) {
		clearPendingElementalSpell();
	}
	activeStances[slot] = spellId;
	refreshStanceState(notifyClient);
	return true;
}

void Player::restoreStance(uint16_t spellId) {
	updateStance(spellId, false, false, false);
}

void Player::refreshStanceState(bool notifyClient) {
	virtue = Virtue_t::None;
	if (const auto standard = activeStances.find(StanceSlot_t::Standard); standard != activeStances.end()) {
		switch (standard->second) {
			case 274:
				virtue = Virtue_t::Harmony;
				break;
			case 275:
				virtue = Virtue_t::Justice;
				break;
			case 276:
				virtue = Virtue_t::Sustain;
				break;
			default:
				break;
		}
	}

	if (!notifyClient) {
		return;
	}

	sendStats();
	sendSkills();
	if (client) {
		client->sendVocationSpecificActiveSpells(getActiveStanceSpellIds());
	}
}

void Player::pruneStances() {
	bool changed = false;
	for (auto it = activeStances.begin(); it != activeStances.end();) {
		const auto &spell = g_spells().getInstantSpellById(it->second);
		const bool invalidSpell = !spell || spell->getStanceSlot() != it->first;
		const bool invalidVocation = spell && !spell->getVocMap().empty() && !spell->getVocMap().contains(getVocationId());
		if (invalidSpell || invalidVocation) {
			if (it->first == StanceSlot_t::Elemental) {
				clearPendingElementalSpell();
			}
			it = activeStances.erase(it);
			changed = true;
		} else {
			++it;
		}
	}

	if (changed) {
		refreshStanceState(true);
	}
}

bool Player::isStanceActive(uint16_t spellId) const {
	for (const auto &entry : activeStances) {
		if (entry.second == spellId) {
			return true;
		}
	}
	return false;
}

std::vector<uint16_t> Player::getActiveStanceSpellIds() const {
	std::vector<uint16_t> spellIds;
	spellIds.reserve(activeStances.size());
	for (const auto &entry : activeStances) {
		spellIds.emplace_back(entry.second);
	}
	return spellIds;
}

void Player::setSerene(bool b, int32_t ticks /* = -1 */) {
	const auto &condition = getCondition(CONDITION_SERENE);
	if (condition && condition->getTicks() > 0) {
		// Serene enforced for some time, dismiss the new serene value
		return;
	}

	if (condition) {
		removeCondition(condition);
	}

	if (b) {
		const auto &newCondition = Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_SERENE, ticks);
		addCondition(newCondition);
	}

	if (virtue == Virtue_t::Justice) {
		sendSkills();
	}
}

void Player::emptyHarmony() {
	harmony = 0;
	sendMonkData(MonkData_t::Harmony, harmony);
}

void Player::fillHarmony() {
	buildHarmony(5);
	sendMonkData(MonkData_t::Harmony, harmony);
}

void Player::buildHarmony(uint8_t charges /* = 1 */) {
	if (harmony == 5) {
		return;
	}

	charges = std::min<uint8_t>(charges, 5 - harmony);
	if (charges == 0) {
		return;
	}

	healFromHarmony(charges);

	harmony += charges;

	sendMonkData(MonkData_t::Harmony, harmony);
}

void Player::spendHarmony() {
	healFromHarmony(harmony);

	harmony = 0;

	if (virtue == Virtue_t::Harmony) {
		buildHarmony();
	}

	sendMonkData(MonkData_t::Harmony, harmony);
}

uint8_t Player::getHarmony() {
	return harmony;
}

void Player::setHarmony(uint8_t newHarmony) {
	harmony = newHarmony;
}

double_t Player::getHarmonyBonus() {
	if (harmony == 0) {
		return 1;
	}

	// Monk Adjustments (Tibia news, 01/09/2026): the base bonus scales with level, 7% + 0.005% per level, and
	// Virtue of Harmony raises that base by 50% (100% while Serene). Each further Harmony point still doubles it.
	double_t harmonyBaseBonus = 7. + 0.005 * static_cast<double_t>(level);

	if (virtue == Virtue_t::Harmony) {
		harmonyBaseBonus *= hasCondition(CONDITION_SERENE) ? 2. : 1.5;
	}

	harmonyBaseBonus += m_wheelPlayer.getStage(WheelStage_t::ASCETIC);

	const auto rawHarmonyBuff = getBuff(BUFF_HARMONYBONUS);
	if (rawHarmonyBuff != 0) {
		const auto harmonyBuff = rawHarmonyBuff - 100;
		harmonyBaseBonus += harmonyBuff;
	}

	if (harmonyBaseBonus <= 0) {
		return 1;
	}

	const double_t bonusPercent = harmonyBaseBonus * (pow(2, harmony - 1)) / 100.;
	return 1 + bonusPercent;
}

std::pair<uint64_t, uint64_t> Player::getHarmonyDamage(double min, double max) {
	auto harmonyBonus = getHarmonyBonus();
	return std::make_pair(min * harmonyBonus, max * harmonyBonus);
}

void Player::updateAimAtTargetSpells(uint16_t spellId, bool enabled) {
	if (enabled) {
		aimAtTargetSpellIds.insert(spellId);
	} else {
		aimAtTargetSpellIds.erase(spellId);
	}
}

const std::unordered_set<uint16_t> &Player::getAimAtTargetSpells() const {
	return aimAtTargetSpellIds;
}

uint32_t Player::beginInstantSpellCast(uint32_t originalTargetId) {
	++nextInstantSpellCastToken;
	if (nextInstantSpellCastToken == 0) {
		++nextInstantSpellCastToken;
	}

	if (pendingInstantSpellCasts.size() >= MAX_PENDING_INSTANT_SPELL_CASTS) {
		pendingInstantSpellCasts.pop_front();
	}
	// Delayed Lua combat keeps this token after the casting callback returns.
	// Bound unconsumed tokens so failed or non-combat casts cannot grow state indefinitely.
	pendingInstantSpellCasts.emplace_back(InstantSpellCastContext {
		.token = nextInstantSpellCastToken,
		.originalTargetId = originalTargetId,
	});
	return nextInstantSpellCastToken;
}

std::optional<uint32_t> Player::consumeHomingMissileRoll(uint32_t castToken) {
	if (castToken == 0) {
		return std::nullopt;
	}

	const auto castIt = std::ranges::find(pendingInstantSpellCasts, castToken, &InstantSpellCastContext::token);
	if (castIt == pendingInstantSpellCasts.end()) {
		return std::nullopt;
	}

	const uint32_t originalTargetId = castIt->originalTargetId;
	pendingInstantSpellCasts.erase(castIt);
	return originalTargetId;
}

std::shared_ptr<Player> Player::getHarmonyHealAlly() const {
	std::shared_ptr<Player> targetPlayer = nullptr;

	// Check if the player is in a party
	if (const auto &party = getParty()) {
		for (const auto &partyMember : party->getPlayers()) {
			if (!partyMember || partyMember->isRemoved() || partyMember->isDead()) {
				continue;
			}

			// Skip healing self during the search
			if (this == partyMember.get()) {
				continue;
			}

			// Skip members that are outside the player's visible screen range
			if (!isInGameWindow(*this, *partyMember)) {
				continue;
			}

			// A member with a small health pool must not take the heal from an injured one
			if (partyMember->getHealth() >= partyMember->getMaxHealth()) {
				continue;
			}

			// Select the injured visible party member with the lowest health
			if (!targetPlayer || partyMember->getHealth() < targetPlayer->getHealth()) {
				targetPlayer = partyMember;
			}
		}
	}

	return targetPlayer;
}

void Player::healFromHarmony(uint8_t charges /* = 1 */) {
	// Monk Adjustments (Tibia news, 01/09/2026): the Virtue heals the monk and its lowest health visible party
	// member, instead of only the lowest of the two.
	const auto thisPlayer = getPlayer();
	Combat::harmonyHeal(thisPlayer, thisPlayer, charges);
	if (const auto targetPlayer = getHarmonyHealAlly()) {
		Combat::harmonyHeal(thisPlayer, targetPlayer, charges);
	}
}

void Player::sendSpellCooldowns() {
	constexpr auto maxu16 = std::numeric_limits<uint16_t>::max();

	for (const auto &condItem : conditions) {
		if (!condItem) {
			continue;
		}

		const ConditionType_t type = condItem->getType();
		const uint32_t subId = condItem->getSubId();

		if (type != CONDITION_SPELLCOOLDOWN && type != CONDITION_SPELLGROUPCOOLDOWN) {
			continue;
		}

		const uint32_t ticks = std::max<int32_t>(0, condItem->getTicks());
		if (ticks == 0) {
			continue;
		}

		if (type == CONDITION_SPELLGROUPCOOLDOWN) {
			auto spellGroupId = static_cast<SpellGroup_t>(subId > maxu16 ? 0u : static_cast<uint16_t>(subId));
			sendSpellGroupCooldown(spellGroupId, ticks);
			continue;
		}

		uint16_t spellId = subId > maxu16 ? 0u : static_cast<uint16_t>(subId);
		const auto &spell = g_spells().getInstantSpellById(spellId);
		if (!spell) {
			continue;
		}
		sendSpellCooldown(spellId, ticks);
	}
}

Player::ExivaRestrictions &Player::getExivaRestrictions() {
	return exivaRestrictions;
}

const Player::ExivaRestrictions &Player::getExivaRestrictions() const {
	return exivaRestrictions;
}

void Player::sendWeaponProficiency() {
	sendWeaponProficiency(getWeaponId(true));
}

void Player::sendWeaponProficiency(uint16_t weaponId) {
	if (client) {
		client->sendWeaponProficiency(weaponId);
	}
}
