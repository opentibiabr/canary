/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "declarations.hpp"
#include "lua/scripts/script_function.hpp"

class Action;
class LuaScriptInterface;
class Player;
class Item;
class Creature;
class Thing;

struct Position;

class Action {
public:
	explicit Action();
	virtual ~Action() = default;

	// Scripting
	virtual bool executeUse(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const Position &fromPosition, const std::shared_ptr<Thing> &target, const Position &toPosition, bool isHotkey);

	bool getAllowFarUse() const {
		return allowFarUse;
	}

	void setAllowFarUse(bool allow) {
		allowFarUse = allow;
	}

	bool getCheckLineOfSight() const {
		return checkLineOfSight;
	}

	void setCheckLineOfSight(bool state) {
		checkLineOfSight = state;
	}

	bool getCheckFloor() const {
		return checkFloor;
	}

	void setCheckFloor(bool state) {
		checkFloor = state;
	}

	const std::vector<uint16_t> &getItemIds() const {
		return itemIds;
	}

	void addItemId(uint16_t id) {
		itemIds.emplace_back(id);
	}

	const std::vector<uint16_t> &getUniqueIds() const {
		return uniqueIds;
	}

	void addUniqueId(uint16_t id) {
		uniqueIds.emplace_back(id);
	}

	const std::vector<uint16_t> &getActionIds() const {
		return actionIds;
	}

	void addActionId(uint16_t id) {
		actionIds.emplace_back(id);
	}

	const std::vector<Position> &getPositions() const {
		return positions;
	}

	void addPosition(const Position &position) {
		positions.emplace_back(position);
	}

	virtual ReturnValue canExecuteAction(const std::shared_ptr<Player> &player, const Position &toPos);

	virtual bool hasOwnErrorHandler() {
		return false;
	}

	virtual std::shared_ptr<Thing> getTarget(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &targetCreature, const Position &toPosition, uint8_t toStackPos) const;

	/// Takes the function on the top of the Lua stack. With any other value there the action has no function.
	bool loadFunction() {
		return m_function.bindFromStack("Action");
	}
	/// A rune and an action of the world keep their function in another place, so this is false for them.
	[[nodiscard]] bool hasFunction() const {
		return m_function.isBound();
	}

private:
	ScriptFunction m_function;

	// Atributes
	bool allowFarUse = false;
	bool checkFloor = true;
	bool checkLineOfSight = true;

	// IDs
	std::vector<uint16_t> itemIds;
	std::vector<uint16_t> uniqueIds;
	std::vector<uint16_t> actionIds;
	std::vector<Position> positions;
};

class Actions {
public:
	Actions();
	~Actions();

	// non-copyable
	Actions(const Actions &) = delete;
	Actions &operator=(const Actions &) = delete;

	static Actions &getInstance();

	bool useItem(const std::shared_ptr<Player> &player, const Position &pos, uint8_t index, const std::shared_ptr<Item> &item, bool isHotkey);
	bool useItemEx(const std::shared_ptr<Player> &player, const Position &fromPos, const Position &toPos, uint8_t toStackPos, const std::shared_ptr<Item> &item, bool isHotkey, const std::shared_ptr<Creature> &creature = nullptr);

	ReturnValue canUse(const std::shared_ptr<Player> &player, const Position &pos) const;
	ReturnValue canUse(const std::shared_ptr<Player> &player, const Position &pos, const std::shared_ptr<Item> &item);
	ReturnValue canUseFar(const std::shared_ptr<Creature> &creature, const Position &toPos, bool checkLineOfSight, bool checkFloor) const;

	bool registerLuaEvent(const std::shared_ptr<Action> &action);
	// Clear maps for reloading
	void clear();

private:
	ReturnValue internalUseItem(const std::shared_ptr<Player> &player, const Position &pos, uint8_t index, const std::shared_ptr<Item> &item, bool isHotkey);
	static void showUseHotkeyMessage(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, uint32_t count);

	using ActionUseMap = std::map<uint16_t, std::shared_ptr<Action>>;
	ActionUseMap useItemMap;
	ActionUseMap uniqueItemMap;
	ActionUseMap actionItemMap;
	std::map<Position, std::shared_ptr<Action>> actionPositionMap;

	std::shared_ptr<Action> getAction(const std::shared_ptr<Item> &item);
};

constexpr auto g_actions = Actions::getInstance;
