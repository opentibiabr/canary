/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <string>
	#include <string_view>
	#include <vector>

	#include <parallel_hashmap/phmap.h>
#endif

#include "declarations.hpp"
#include "game/movement/position.hpp"
#include "lua/global/shared_object.hpp"
#include "lua/scripts/script_function.hpp"

class Creature;
class Item;
class Items;
class ItemType;
class Player;
class Tile;

/// What happens when a creature steps on a tile, when an item is put on a tile, or when a player wears an item.
/// It has the function of a script, or only the native function of its kind.
class MoveEvent final : public SharedObject {
public:
	MoveEvent_t getEventType() const {
		return m_eventType;
	}
	/// Also chooses the native function of the kind.
	void setEventType(MoveEvent_t type);

	/// Each one returns 1 when the event accepts what happened. A step without an item is the one of a position.
	uint32_t fireStep(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos) const;
	uint32_t fireEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck);
	/// Without a tile item, the event belongs to the item that moved or to the position.
	uint32_t fireItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos) const;

	/// Takes the function on the top of the Lua stack. With any other value there, the event stays with a script that always fails.
	bool loadFunction();
	/// If a script gave a function to the event, also when this function was not a real one.
	[[nodiscard]] bool isScripted() const {
		return m_isScripted;
	}
	[[nodiscard]] bool isFunctionMissing() const {
		return m_isScripted && !m_function.isBound();
	}

	/// The places of the inventory where the event runs, as bits.
	uint32_t getSlot() const {
		return m_slot;
	}
	void setSlot(uint32_t slot) {
		m_slot = slot;
	}

	// What the player needs to wear the item

	uint32_t getReqLevel() const {
		return m_requiredLevel;
	}
	void setRequiredLevel(uint32_t level) {
		m_requiredLevel = level;
	}
	uint32_t getReqMagLv() const {
		return m_requiredMagicLevel;
	}
	void setRequiredMagLevel(uint32_t level) {
		m_requiredMagicLevel = level;
	}
	bool isPremium() const {
		return m_needsPremium;
	}
	void setNeedPremium(bool needsPremium) {
		m_needsPremium = needsPremium;
	}
	const std::string &getVocationString() const {
		return m_vocationText;
	}
	void setVocationString(std::string_view text) {
		m_vocationText = text;
	}
	const std::map<uint16_t, bool> &getVocEquipMap() const {
		return m_vocations;
	}
	void addVocEquipMap(const std::string &vocationName);
	/// Which of the requirements count, as bits.
	uint32_t getWieldInfo() const {
		return m_wieldInfo;
	}
	void setWieldInfo(WieldInfo_t info) {
		m_wieldInfo |= info;
	}
	/// Writes the requirements in the type of an item, for its description.
	void applyRequirements(ItemType &itemType) const;
	[[nodiscard]] bool canBeWornBy(const Player &player) const;

	// The keys. Each call adds one.

	const std::vector<uint32_t> &getItemIds() const {
		return m_itemIds;
	}
	void setItemId(uint32_t id) {
		m_itemIds.emplace_back(id);
	}
	const std::vector<uint32_t> &getUniqueIds() const {
		return m_uniqueIds;
	}
	void setUniqueId(uint32_t id) {
		m_uniqueIds.emplace_back(id);
	}
	const std::vector<uint32_t> &getActionIds() const {
		return m_actionIds;
	}
	void setActionId(uint32_t id) {
		m_actionIds.emplace_back(id);
	}
	const std::vector<Position> &getPositions() const {
		return m_positions;
	}
	void setPosition(const Position &pos) {
		m_positions.emplace_back(pos);
	}

	/// If it comes from items.xml, and not from a script.
	bool isFromXml() const {
		return m_isFromXml;
	}
	void setFromXml(bool isFromXml) {
		m_isFromXml = isFromXml;
	}

	static uint32_t StepInField(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos);
	static uint32_t StepOutField(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos);

	static uint32_t AddItemField(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos);
	static uint32_t RemoveItemField(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos);

	static uint32_t EquipItem(const std::shared_ptr<MoveEvent> &moveEvent, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool boolean);
	static uint32_t DeEquipItem(const std::shared_ptr<MoveEvent> &, const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool boolean);

private:
	bool executeStep(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Item> &item, const Position &pos) const;
	bool executeEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) const;
	bool executeItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Item> &tileItem, const Position &pos) const;

	ScriptFunction m_function;
	bool m_isScripted = false;
	bool m_isFromXml = false;
	bool m_needsPremium = false;
	MoveEvent_t m_eventType = MOVE_EVENT_NONE;

	uint32_t m_slot = SLOTP_WHEREEVER;
	uint32_t m_requiredLevel = 0;
	uint32_t m_requiredMagicLevel = 0;
	uint32_t m_wieldInfo = 0;
	std::string m_vocationText;
	std::map<uint16_t, bool> m_vocations;

	decltype(&StepInField) m_nativeStep = nullptr;
	decltype(&EquipItem) m_nativeEquip = nullptr;
	/// Two of the kinds of item moves have none.
	decltype(&AddItemField) m_nativeItemMove = nullptr;

	std::vector<uint32_t> m_itemIds;
	std::vector<uint32_t> m_uniqueIds;
	std::vector<uint32_t> m_actionIds;
	std::vector<Position> m_positions;
};

/// All the movement events of the server.
class MoveEvents {
public:
	MoveEvents() = default;
	~MoveEvents() = default;

	// non-copyable
	MoveEvents(const MoveEvents &) = delete;
	MoveEvents &operator=(const MoveEvents &) = delete;

	static MoveEvents &getInstance();

	uint32_t onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &tile, MoveEvent_t eventType) const;
	uint32_t onItemMove(const std::shared_ptr<Item> &item, const std::shared_ptr<Tile> &tile, bool isAdd) const;
	/// With "isCheck" it only answers if the player can wear the item.
	uint32_t onPlayerEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck) const;
	uint32_t onPlayerDeEquip(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot) const;

	/// The event of this kind that runs for the item: the first one of its unique id, of its action id or of its id, in this order.
	std::shared_ptr<MoveEvent> getEvent(const std::shared_ptr<Item> &item, MoveEvent_t eventType) const;

	/// Registers the event by its item ids. An event without a script has no other key.
	bool registerLuaItemEvent(const std::shared_ptr<MoveEvent> &moveEvent);
	/// Registers the event by the first group of keys that has a free one: item ids, unique ids, action ids, positions.
	bool registerLuaEvent(const std::shared_ptr<MoveEvent> &moveEvent);

	/// Removes the events of the scripts. The ones of items.xml stay until the items are read again.
	void clearScripts();
	/// Removes the events of items.xml. The ones of the scripts stay, because reading the items does not run the scripts again.
	void clearItemsXml();
	/// Writes again what the equip events of the scripts say about their items, after the items were read again.
	void restoreScriptRequirements(Items &items) const;

	/// If there is an event of any kind.
	bool hasItemId(uint32_t itemId) const;
	bool hasUniqueId(uint32_t uniqueId) const;
	bool hasPosition(const Position &position) const;

private:
	/// The events of one key. The ones of items.xml are the first. A script can change the list while its event runs, so nobody
	/// keeps a reference to it during a call.
	using EventList = std::vector<std::shared_ptr<MoveEvent>>;
	/// A key that is there has at least one event.
	template <typename Key>
	using EventIndex = phmap::flat_hash_map<Key, EventList>;

	struct KindIndexes {
		EventIndex<uint32_t> byItemId;
		EventIndex<uint32_t> byUniqueId;
		EventIndex<uint32_t> byActionId;
		EventIndex<Position> byPosition;
	};

	static bool canRegister(const MoveEvent &moveEvent);
	bool registerItemIds(const std::shared_ptr<MoveEvent> &moveEvent);
	/// Refuses only the keys that already have an equal event. Returns true when the event got at least one key.
	template <typename Key>
	static bool registerEvent(EventIndex<Key> &index, const std::vector<Key> &keys, const std::shared_ptr<MoveEvent> &moveEvent);
	void removeEvents(bool fromXml);

	std::shared_ptr<MoveEvent> getPositionEvent(const Position &position, MoveEvent_t eventType) const;
	std::shared_ptr<MoveEvent> getSlotEvent(const std::shared_ptr<Item> &item, MoveEvent_t eventType, Slots_t slot) const;
	uint32_t changeEquipment(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, Slots_t slot, bool isCheck, MoveEvent_t eventType) const;

	/// One entry for each kind, so a step does not search among the many events of the equipment.
	std::array<KindIndexes, MOVE_EVENT_LAST> m_indexes;
};

constexpr auto g_moveEvents = MoveEvents::getInstance;
