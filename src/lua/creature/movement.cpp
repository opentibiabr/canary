/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/movement.hpp"
#include "world/world_behaviors.hpp"
#include "world/world_runtime.hpp"

#include "lib/di/container.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/conditions/player_conditions.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "lua/scripts/scripts.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "items/item.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <type_traits>

	#include <fmt/format.h>
#endif

namespace {
	/// Reads the thing again for each index, because the script of an item can change the tile.
	std::shared_ptr<Item> getTileItem(const Tile &tile, size_t index) {
		const auto thing = tile.getThing(index);
		return thing ? thing->getItem() : nullptr;
	}

	/// The bit of an inventory slot, or 0 for a place where nothing is worn.
	uint32_t getSlotBit(Slots_t slot) {
		static_assert(SLOTP_HEAD == 1U << (CONST_SLOT_HEAD - 1) && SLOTP_NECKLACE == 1U << (CONST_SLOT_NECKLACE - 1) && SLOTP_BACKPACK == 1U << (CONST_SLOT_BACKPACK - 1));
		static_assert(SLOTP_ARMOR == 1U << (CONST_SLOT_ARMOR - 1) && SLOTP_RIGHT == 1U << (CONST_SLOT_RIGHT - 1) && SLOTP_LEFT == 1U << (CONST_SLOT_LEFT - 1));
		static_assert(SLOTP_LEGS == 1U << (CONST_SLOT_LEGS - 1) && SLOTP_FEET == 1U << (CONST_SLOT_FEET - 1) && SLOTP_RING == 1U << (CONST_SLOT_RING - 1));
		static_assert(SLOTP_AMMO == 1U << (CONST_SLOT_AMMO - 1));
		return slot >= CONST_SLOT_HEAD && slot <= CONST_SLOT_AMMO ? 1U << (slot - 1) : 0;
	}

	bool acceptsAll(const MoveEvent &) {
		return true;
	}

	// These return a copy of the pointer: the script of the event can remove it from the index, and it must live until its call ends.

	template <typename Index, typename Accepts>
	std::shared_ptr<MoveEvent> findEvent(const Index &index, const typename Index::key_type &key, const Accepts &accepts) {
		if (index.empty()) {
			return nullptr;
		}
		const auto found = index.find(key);
		if (found == index.end()) {
			return nullptr;
		}
		for (const auto &moveEvent : found->second) {
			if (accepts(*moveEvent)) {
				return moveEvent;
			}
		}
		return nullptr;
	}

	template <typename Index, typename Accepts>
	std::shared_ptr<MoveEvent> findEventByAttribute(const Index &index, const Item &item, ItemAttribute_t attribute, const Accepts &accepts) {
		if (index.empty() || !item.hasAttribute(attribute)) {
			return nullptr;
		}
		return findEvent(index, item.getAttribute<uint16_t>(attribute), accepts);
	}
}

MoveEvents &MoveEvents::getInstance() {
	return inject<MoveEvents>();
}

// Registration

bool MoveEvents::canRegister(const MoveEvent &moveEvent) {
	if (moveEvent.getEventType() >= MOVE_EVENT_LAST) {
		g_logger().warn("[{}] missing type for script: {}", __FUNCTION__, g_scripts().getScriptInterface().getLoadingScriptName());
		return false;
	}
	if (moveEvent.isFunctionMissing()) {
		g_logger().warn("[{}] missing function for script: {}", __FUNCTION__, g_scripts().getScriptInterface().getLoadingScriptName());
		return false;
	}
	return true;
}

template <typename Key>
bool MoveEvents::registerEvent(EventIndex<Key> &index, const std::vector<Key> &keys, const std::shared_ptr<MoveEvent> &moveEvent) {
	bool isRegistered = false;
	for (const auto &key : keys) {
		auto &events = index[key];
		if constexpr (std::is_same_v<Key, Position>) {
			if (!events.empty()) {
				g_logger().warn("[{}] duplicate move event found: {}, for script {}", __FUNCTION__, key.toString(), g_scripts().getScriptInterface().getLoadingScriptName());
				continue;
			}
		} else {
			// Two events of an item can wait for different slots.
			if (std::ranges::find(events, moveEvent->getSlot(), &MoveEvent::getSlot) != events.end()) {
				g_logger().warn("[{}] duplicate move event found: {}, for script: {}", __FUNCTION__, key, g_scripts().getScriptInterface().getLoadingScriptName());
				continue;
			}
		}

		const auto place = moveEvent->isFromXml() ? std::ranges::find(events, false, &MoveEvent::isFromXml) : events.end();
		events.insert(place, moveEvent);
		isRegistered = true;
	}
	return isRegistered;
}

bool MoveEvents::registerItemIds(const std::shared_ptr<MoveEvent> &moveEvent) {
	if (moveEvent->getEventType() == MOVE_EVENT_EQUIP) {
		// Also for an id that the index refuses.
		for (const auto itemId : moveEvent->getItemIds()) {
			moveEvent->applyRequirements(Item::items.getItemType(itemId));
		}
	}
	return registerEvent(m_indexes[moveEvent->getEventType()].byItemId, moveEvent->getItemIds(), moveEvent);
}

bool MoveEvents::registerLuaItemEvent(const std::shared_ptr<MoveEvent> &moveEvent) {
	return canRegister(*moveEvent) && registerItemIds(moveEvent);
}

bool MoveEvents::registerLuaEvent(const std::shared_ptr<MoveEvent> &moveEvent) {
	if (!canRegister(*moveEvent)) {
		return false;
	}

	auto &indexes = m_indexes[moveEvent->getEventType()];
	if (registerItemIds(moveEvent)
	    || registerEvent(indexes.byUniqueId, moveEvent->getUniqueIds(), moveEvent)
	    || registerEvent(indexes.byActionId, moveEvent->getActionIds(), moveEvent)
	    || registerEvent(indexes.byPosition, moveEvent->getPositions(), moveEvent)) {
		return true;
	}

	g_logger().warn("[{}] missing id, aid, uid or position for script: {}", __FUNCTION__, g_scripts().getScriptInterface().getLoadingScriptName());
	return false;
}

void MoveEvents::clearScripts() {
	removeEvents(false);
}

void MoveEvents::clearItemsXml() {
	removeEvents(true);
}

void MoveEvents::removeEvents(bool fromXml) {
	const auto removeFrom = [fromXml](auto &index) {
		for (auto it = index.begin(); it != index.end();) {
			std::erase_if(it->second, [fromXml](const auto &moveEvent) {
				return moveEvent->isFromXml() == fromXml;
			});
			if (it->second.empty()) {
				index.erase(it++);
			} else {
				++it;
			}
		}
	};
	for (auto &indexes : m_indexes) {
		removeFrom(indexes.byItemId);
		removeFrom(indexes.byUniqueId);
		removeFrom(indexes.byActionId);
		removeFrom(indexes.byPosition);
	}
}

void MoveEvents::restoreScriptRequirements(Items &items) const {
	for (const auto &[itemId, events] : m_indexes[MOVE_EVENT_EQUIP].byItemId) {
		if (!items.hasItemType(itemId)) {
			continue;
		}
		for (const auto &moveEvent : events) {
			if (!moveEvent->isFromXml()) {
				moveEvent->applyRequirements(items.getItemType(itemId));
			}
		}
	}
}

// Search

bool MoveEvents::hasItemId(uint32_t itemId) const {
	return std::ranges::any_of(m_indexes, [itemId](const auto &indexes) {
		return indexes.byItemId.contains(itemId);
	});
}

bool MoveEvents::hasUniqueId(uint32_t uniqueId) const {
	return std::ranges::any_of(m_indexes, [uniqueId](const auto &indexes) {
		return indexes.byUniqueId.contains(uniqueId);
	});
}

bool MoveEvents::hasPosition(const Position &position) const {
	return std::ranges::any_of(m_indexes, [&position](const auto &indexes) {
		return indexes.byPosition.contains(position);
	});
}

std::shared_ptr<MoveEvent> MoveEvents::getEvent(const std::shared_ptr<Item> &item, MoveEvent_t eventType) const {
	const auto &indexes = m_indexes[eventType];
	if (auto moveEvent = findEventByAttribute(indexes.byUniqueId, *item, ItemAttribute_t::UNIQUEID, acceptsAll)) {
		return moveEvent;
	}
	if (auto moveEvent = findEventByAttribute(indexes.byActionId, *item, ItemAttribute_t::ACTIONID, acceptsAll)) {
		return moveEvent;
	}
	return findEvent(indexes.byItemId, item->getID(), acceptsAll);
}

std::shared_ptr<MoveEvent> MoveEvents::getSlotEvent(const std::shared_ptr<Item> &item, MoveEvent_t eventType, Slots_t slot) const {
	const auto acceptsSlot = [slotBit = getSlotBit(slot)](const MoveEvent &moveEvent) {
		return (moveEvent.getSlot() & slotBit) != 0;
	};
	const auto &indexes = m_indexes[eventType];
	if (auto moveEvent = findEventByAttribute(indexes.byActionId, *item, ItemAttribute_t::ACTIONID, acceptsSlot)) {
		return moveEvent;
	}
	return findEvent(indexes.byItemId, item->getID(), acceptsSlot);
}

std::shared_ptr<MoveEvent> MoveEvents::getPositionEvent(const Position &position, MoveEvent_t eventType) const {
	return findEvent(m_indexes[eventType].byPosition, position, acceptsAll);
}

// What happens in the game

uint32_t MoveEvents::onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &tile, MoveEvent_t eventType) const {
	const Position &pos = tile->getPosition();
	uint32_t result = 1;
	if (const auto moveEvent = getPositionEvent(pos, eventType)) {
		result &= moveEvent->fireStep(creature, nullptr, pos);
	}

	auto &worldBehaviors = g_game().worldLayers().behaviors();
	const size_t lastIndex = tile->getLastIndex();
	for (size_t index = tile->getFirstIndex(); index < lastIndex; ++index) {
		const auto tileItem = getTileItem(*tile, index);
		if (!tileItem) {
			continue;
		}

		if (const auto worldAnswer = worldBehaviors.step(tileItem, creature, pos, eventType == MOVE_EVENT_STEP_IN)) {
			if (!*worldAnswer) {
				return 0;
			}
			continue;
		}

		if (const auto moveEvent = getEvent(tileItem, eventType)) {
			const auto answer = moveEvent->fireStep(creature, tileItem, pos);
			if (answer == 0) {
				break;
			}
			result &= answer;
		}
	}
	return result;
}

uint32_t MoveEvents::onItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Tile> &tile, bool isAdd) const {
	const auto itemKind = isAdd ? MOVE_EVENT_ADD_ITEM : MOVE_EVENT_REMOVE_ITEM;
	const auto tileItemKind = isAdd ? MOVE_EVENT_ADD_ITEM_ITEMTILE : MOVE_EVENT_REMOVE_ITEM_ITEMTILE;
	const Position &pos = tile->getPosition();
	uint32_t result = 1;
	if (const auto moveEvent = getPositionEvent(pos, itemKind)) {
		result &= moveEvent->fireItemMove(item, nullptr, pos);
	}

	auto &worldBehaviors = g_game().worldLayers().behaviors();
	if (const auto worldAnswer = worldBehaviors.move(item, item, nullptr, pos, isAdd)) {
		if (!*worldAnswer) {
			return 0;
		}
	} else if (const auto moveEvent = getEvent(item, itemKind)) {
		result &= moveEvent->fireItemMove(item, nullptr, pos);
	}

	const size_t lastIndex = tile->getLastIndex();
	for (size_t index = tile->getFirstIndex(); index < lastIndex; ++index) {
		const auto tileItem = getTileItem(*tile, index);
		if (!tileItem) {
			continue;
		}

		if (tileItem != item) {
			if (const auto worldAnswer = worldBehaviors.move(tileItem, item, tileItem, pos, isAdd)) {
				if (!*worldAnswer) {
					return 0;
				}
				continue;
			}
		} else if (worldBehaviors.owns(tileItem, isAdd ? "onAddItem" : "onRemoveItem")) {
			// The world already received the move of this item.
			continue;
		}

		if (const auto moveEvent = getEvent(tileItem, tileItemKind); moveEvent && moveEvent->fireItemMove(item, tileItem, pos) == 0) {
			break;
		}
	}
	return result;
}

uint32_t MoveEvents::onPlayerEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) const {
	return changeEquipment(player, item, slot, isCheck, MOVE_EVENT_EQUIP);
}

uint32_t MoveEvents::onPlayerDeEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot) const {
	return changeEquipment(player, item, slot, false, MOVE_EVENT_DEEQUIP);
}

uint32_t MoveEvents::changeEquipment(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck, MoveEvent_t eventType) const {
	const bool isEquip = eventType == MOVE_EVENT_EQUIP;
	auto &worldBehaviors = g_game().worldLayers().behaviors();
	if (const auto worldAnswer = worldBehaviors.equip(item, player, slot, isCheck, isEquip)) {
		g_callbacks().executeCallback(EventCallback_t::playerOnInventoryUpdate, player, item, slot, isEquip);
		return *worldAnswer ? 1 : 0;
	}
	if (worldBehaviors.owns(item, isEquip ? "onEquip" : "onDeEquip")) {
		return 1;
	}

	const auto moveEvent = getSlotEvent(item, eventType, slot);
	if (!moveEvent) {
		return 1;
	}
	g_callbacks().executeCallback(EventCallback_t::playerOnInventoryUpdate, player, item, slot, isEquip);
	return moveEvent->fireEquip(player, item, slot, isCheck);
}

/*
================
 MoveEvent class
================
*/

void MoveEvent::setEventType(MoveEvent_t type) {
	m_eventType = type;
	switch (type) {
		case MOVE_EVENT_STEP_IN:
			m_nativeStep = StepInField;
			break;
		case MOVE_EVENT_STEP_OUT:
			m_nativeStep = StepOutField;
			break;
		case MOVE_EVENT_EQUIP:
			m_nativeEquip = EquipItem;
			break;
		case MOVE_EVENT_DEEQUIP:
			m_nativeEquip = DeEquipItem;
			break;
		case MOVE_EVENT_ADD_ITEM_ITEMTILE:
			m_nativeItemMove = AddItemField;
			break;
		case MOVE_EVENT_REMOVE_ITEM:
			m_nativeItemMove = RemoveItemField;
			break;
		default:
			// Nothing happens by itself in the other kinds, and their events need a script.
			break;
	}
}

bool MoveEvent::loadFunction() {
	m_isScripted = true;
	return m_function.bindFromStack("MoveEvent");
}

void MoveEvent::addVocEquipMap(const std::string &vocationName) {
	m_vocations[g_vocations().getVocationId(vocationName)] = true;
}

void MoveEvent::applyRequirements(ItemType &itemType) const {
	itemType.wieldInfo = m_wieldInfo;
	itemType.minReqLevel = m_requiredLevel;
	itemType.minReqMagicLevel = m_requiredMagicLevel;
	itemType.vocationString = m_vocationText;
}

uint32_t MoveEvent::StepInField(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &) {
	if (creature == nullptr) {
		g_logger().error("[MoveEvent::StepInField] - Creature is nullptr");
		return 0;
	}

	if (item == nullptr) {
		g_logger().error("[MoveEvent::StepInField] - Item is nullptr");
		return 0;
	}

	const auto &field = item->getMagicField();
	if (field) {
		field->onStepInField(creature);
		return 1;
	}

	return LUA_ERROR_ITEM_NOT_FOUND;
}

uint32_t MoveEvent::StepOutField(const std::shared_ptr<Creature> &, const std::shared_ptr<Item> &, const Position &) {
	return 1;
}

uint32_t MoveEvent::AddItemField(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &, const Position &) {
	if (item == nullptr) {
		g_logger().error("[MoveEvent::AddItemField] - Item is nullptr");
		return 0;
	}

	if (const auto &field = item->getMagicField()) {
		const auto &tile = item->getTile();
		if (tile == nullptr) {
			g_logger().debug("[MoveEvent::AddItemField] - Tile is nullptr");
			return 0;
		}
		const CreatureVector* creatures = tile->getCreatures();
		if (creatures == nullptr) {
			g_logger().debug("[MoveEvent::AddItemField] - Creatures is nullptr");
			return 0;
		}
		for (auto &creature : *creatures) {
			if (field == nullptr) {
				g_logger().debug("[MoveEvent::AddItemField] - MagicField is nullptr");
				return 0;
			}

			field->onStepInField(creature);
		}
		return 1;
	}
	return LUA_ERROR_ITEM_NOT_FOUND;
}

uint32_t MoveEvent::RemoveItemField(const std::shared_ptr<Item> &, const std::shared_ptr<Item> &, const Position &) {
	return 1;
}

uint32_t MoveEvent::EquipItem(const std::shared_ptr<MoveEvent> &moveEvent, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) {
	if (player == nullptr) {
		g_logger().error("[MoveEvent::EquipItem] - Player is nullptr");
		return 0;
	}

	if (item == nullptr) {
		g_logger().error("[MoveEvent::EquipItem] - Item is nullptr");
		return 0;
	}

	if (!player->hasFlag(PlayerFlags_t::IgnoreWeaponCheck) && moveEvent->getWieldInfo() != 0) {
		if (player->getLevel() < moveEvent->getReqLevel() || player->getMagicLevel() < moveEvent->getReqMagLv()) {
			return 0;
		}

		if (moveEvent->isPremium() && !player->isPremium()) {
			return 0;
		}

		const std::map<uint16_t, bool> &vocEquipMap = moveEvent->getVocEquipMap();
		if (!vocEquipMap.empty() && !vocEquipMap.contains(player->getVocationId())) {
			return 0;
		}
	}

	if (isCheck) {
		return 1;
	}

	const ItemType &it = Item::items[item->getID()];
	if (it.transformEquipTo != 0) {
		g_game().transformItem(item, it.transformEquipTo);
	}

	if (player->isItemAbilityEnabled(slot)) {
		g_logger().debug("[{}] item ability is already enabled", __FUNCTION__);
		return 1;
	}

	player->setItemAbility(slot, true);

	g_imbuementDecay().startImbuementDecay(item);

	for (uint8_t slotid = 0; slotid < item->getImbuementSlot(); slotid++) {
		player->updateImbuementTrackerStats();
		ImbuementInfo imbuementInfo;
		if (!item->getImbuementInfo(slotid, &imbuementInfo)) {
			continue;
		}

		player->addItemImbuementStats(imbuementInfo.imbuement);
	}

	if (it.abilities) {
		PlayerConditions(*player).startItemStates(static_cast<ConditionId_t>(slot), *it.abilities);

		if (item->getSpeed() != 0) {
			g_game().changePlayerSpeed(player, item->getSpeed());
		}

		PlayerConditions(*player).startItemCare(static_cast<ConditionId_t>(slot), *it.abilities);

		// Skill and stats modifiers
		for (int32_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
			if (item->getSkill(static_cast<skills_t>(i)) != 0) {
				player->setVarSkill(static_cast<skills_t>(i), item->getSkill(static_cast<skills_t>(i)));
			}
		}

		for (int32_t s = STAT_FIRST; s <= STAT_LAST; ++s) {
			if (item->getStat(static_cast<stats_t>(s)) != 0) {
				player->setVarStats(static_cast<stats_t>(s), item->getStat(static_cast<stats_t>(s)));
			}

			if (it.abilities->statsPercent[s]) {
				player->setVarStats(static_cast<stats_t>(s), static_cast<int32_t>(player->getDefaultStats(static_cast<stats_t>(s)) * ((it.abilities->statsPercent[s] - 100) / 100.f)));
			}
		}
	}

	// Updates the main backpack as unasigned if there is no item equipped
	if (slot == CONST_SLOT_BACKPACK) {
		g_logger().debug("[{}] does not have backpack, trying to add new container as unasigned", __FUNCTION__);
		player->setMainBackpackUnassigned(item->getContainer());
	}

	if (slot == CONST_SLOT_LEFT || slot == CONST_SLOT_RIGHT) {
		player->refreshEquippedWeaponProficiency();
	}
	player->sendSpellDataModifications();

	player->sendStats();
	player->sendSkills();
	player->updatePartyMantra();
	return 1;
}

uint32_t MoveEvent::DeEquipItem(const std::shared_ptr<MoveEvent> &, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool) {
	if (player == nullptr) {
		g_logger().error("[MoveEvent::EquipItem] - Player is nullptr");
		return 0;
	}

	if (item == nullptr) {
		g_logger().error("[MoveEvent::EquipItem] - Item is nullptr");
		return 0;
	}

	if (!player->isItemAbilityEnabled(slot)) {
		g_logger().debug("[{}] item ability is not enabled", __FUNCTION__);
		return 1;
	}

	const ItemType &it = Item::items[item->getID()];
	player->setItemAbility(slot, false);

	g_imbuementDecay().stopImbuementDecay(item);

	for (uint8_t slotid = 0; slotid < item->getImbuementSlot(); slotid++) {
		player->updateImbuementTrackerStats();
		ImbuementInfo imbuementInfo;
		if (!item->getImbuementInfo(slotid, &imbuementInfo)) {
			continue;
		}

		player->removeItemImbuementStats(imbuementInfo.imbuement);
	}

	if (it.abilities) {
		PlayerConditions(*player).endItemStates(static_cast<ConditionId_t>(slot), *it.abilities);

		for (int32_t s = STAT_FIRST; s <= STAT_LAST; ++s) {
			if (it.abilities->statsPercent[s]) {
				player->setVarStats(static_cast<stats_t>(s), -static_cast<int32_t>(player->getDefaultStats(static_cast<stats_t>(s)) * ((it.abilities->statsPercent[s] - 100) / 100.f)));
			}
		}
	}

	for (int32_t i = SKILL_FIRST; i <= SKILL_LAST; ++i) {
		if (item->getSkill(static_cast<skills_t>(i)) != 0) {
			player->setVarSkill(static_cast<skills_t>(i), -item->getSkill(static_cast<skills_t>(i)));
		}
	}

	for (int32_t s = STAT_FIRST; s <= STAT_LAST; ++s) {
		if (item->getStat(static_cast<stats_t>(s))) {
			player->setVarStats(static_cast<stats_t>(s), -item->getStat(static_cast<stats_t>(s)));
		}
	}

	if (item->getSpeed() != 0) {
		g_game().changePlayerSpeed(player, -item->getSpeed());
	}

	if (it.abilities) {
		PlayerConditions(*player).endItemCare(*it.abilities);
	}

	// An item that expires in its slot becomes the item of decayTo. Its paused form would be worn at once and give the bonus again.
	const bool isExpired = item->getDecaying() == DECAYING_FALSE && item->canDecay() && player->getInventoryItem(slot) == item;
	if (it.transformDeEquipTo != 0 && !isExpired) {
		g_game().transformItem(item, it.transformDeEquipTo);
	}

	if (slot == CONST_SLOT_LEFT || slot == CONST_SLOT_RIGHT) {
		player->refreshEquippedWeaponProficiency(slot);
	}
	player->sendSpellDataModifications();

	player->sendStats();
	player->sendSkills();
	player->updatePartyMantra();
	return 1;
}

uint32_t MoveEvent::fireStep(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos) const {
	if (m_isScripted) {
		return executeStep(creature, item, pos) ? 1 : 0;
	}
	return m_nativeStep(creature, item, pos);
}

uint32_t MoveEvent::fireEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) {
	const auto result = m_nativeEquip(static_self_cast<MoveEvent>(), player, item, slot, isCheck);
	if (!m_isScripted || result != 1) {
		return result;
	}
	return executeEquip(player, item, slot, isCheck) ? 1 : 0;
}

uint32_t MoveEvent::fireItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos) const {
	if (m_isScripted) {
		return executeItemMove(item, tileItem, pos) ? 1 : 0;
	}
	if (!m_nativeItemMove) {
		g_logger().error("[MoveEvent::fireAddRemItem - Item {} item on position: {}] Move function is nullptr.", item->getName(), pos.toString());
		return 0;
	}
	return m_nativeItemMove(item, tileItem, pos);
}

bool MoveEvent::executeStep(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos) const {
	const Position &fromPosition = creature->getLastPosition();
	// The player did not come from another tile, for example after a login on the teleport. The temple is a safe place.
	if (m_eventType == MOVE_EVENT_STEP_IN && item && fromPosition == pos && Item::items[item->getID()].isTeleport()) {
		if (const auto player = creature->getPlayer()) {
			g_logger().warn("[{}] cannot teleport player: {}, to the same position: {} of fromPosition: {}", __FUNCTION__, player->getName(), pos.toString(), fromPosition.toString());
			g_game().internalTeleport(player, player->getTemplePosition());
			player->sendMagicEffect(player->getTemplePosition(), CONST_ME_TELEPORT);
			player->sendCancelMessage(getReturnMessage(RETURNVALUE_CONTACTADMINISTRATOR));
			return false;
		}
	}

	// onStepIn(creature, item, pos, fromPosition)
	// onStepOut(creature, item, pos, fromPosition)
	const auto describeCaller = [&creature, &item, &pos] {
		if (item) {
			return fmt::format("[MoveEvent::executeStep - Creature {} item {}, position {}] ", creature->getName(), item->getName(), pos.toString());
		}
		return fmt::format("[MoveEvent::executeStep - Creature {}, position {}] ", creature->getName(), pos.toString());
	};
	return m_function.callForAnswer(describeCaller, creature, item, pos, fromPosition);
}

bool MoveEvent::executeEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) const {
	// onEquip(player, item, slot, isCheck)
	// onDeEquip(player, item, slot, isCheck)
	const auto describeCaller = [&player, &item] {
		return fmt::format("[MoveEvent::executeEquip - Player {} item {}] ", player->getName(), item->getName());
	};
	return m_function.callForAnswer(describeCaller, player, item, slot, isCheck);
}

bool MoveEvent::executeItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos) const {
	if (!tileItem) {
		// onAddItem(moveItem, pos)
		// onRemoveItem(moveItem, pos)
		const auto describeCaller = [&item, &pos] {
			return fmt::format("[MoveEvent::executeAddRemItem - Item {} item on position: {}] ", item->getName(), pos.toString());
		};
		return m_function.callForAnswer(describeCaller, item, pos);
	}

	// onAddItem(moveItem, tileItem, pos)
	// onRemoveItem(moveItem, tileItem, pos)
	const auto describeCaller = [&item, &pos] {
		return fmt::format("[MoveEvent::executeAddRemItem - Item {} item on tile x: {} y: {} z: {}] ", item->getName(), pos.getX(), pos.getY(), pos.getZ());
	};
	return m_function.callForAnswer(describeCaller, item, tileItem, pos);
}
