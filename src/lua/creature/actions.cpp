/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/actions.hpp"
#include "world/world_behaviors.hpp"
#include "world/world_runtime.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/players/player.hpp"
#include "enums/account_group_type.hpp"
#include "game/game.hpp"
#include "items/bed.hpp"
#include "items/containers/container.hpp"
#include "items/containers/depot/depotlocker.hpp"
#include "items/containers/rewards/reward.hpp"
#include "items/containers/rewards/rewardchest.hpp"
#include "lua/scripts/scripts.hpp"
#include "lib/di/container.hpp"

namespace {
	/// A script reads the fields of the target without a check, so a use without a target gives it a table with zeros and not nil.
	struct UseTarget {
		const std::shared_ptr<Thing> &thing;

		void push(lua_State* L) const {
			Lua::pushThing(L, thing);
		}
	};

	/// The first action of a key keeps it, and each one that comes later is a warning. Returns true when the action got at least one key.
	template <typename Key, typename DescribeDuplicate>
	bool registerKeys(std::map<Key, std::shared_ptr<Action>> &actions, const std::vector<Key> &keys, const std::shared_ptr<Action> &action, const DescribeDuplicate &describeDuplicate) {
		bool isRegistered = false;
		for (const auto &key : keys) {
			if (actions.try_emplace(key, action).second) {
				isRegistered = true;
			} else {
				g_logger().warn("{}, for script: {}", describeDuplicate(key), g_scripts().getScriptInterface().getLoadingScriptName());
			}
		}
		return isRegistered;
	}
} // namespace

Actions::Actions() = default;
Actions::~Actions() = default;

Actions &Actions::getInstance() {
	return inject<Actions>();
}

void Actions::clear() {
	useItemMap.clear();
	uniqueItemMap.clear();
	actionItemMap.clear();
	actionPositionMap.clear();
}

bool Actions::registerLuaEvent(const std::shared_ptr<Action> &action) {
	const auto registerIds = [&action](ActionUseMap &actions, const std::vector<uint16_t> &ids, std::string_view start, std::string_view kind) {
		return registerKeys(actions, ids, action, [&ids, start, kind](uint16_t id) {
			return fmt::format("{} registered item with {}: {} in range from {}: {}, to {}: {}", start, kind, id, kind, ids.front(), kind, ids.back());
		});
	};
	const auto describePosition = [](const Position &position) {
		return fmt::format("[registerLuaPositionEvent] duplicate registered script with range position: {}", position.toString());
	};

	// Only the first kind of key that registers something is used.
	if (registerIds(useItemMap, action->getItemIds(), "[registerLuaItemEvent] - Duplicate", "id")
	    || registerIds(uniqueItemMap, action->getUniqueIds(), "[registerLuaUniqueEvent] duplicate", "uid")
	    || registerIds(actionItemMap, action->getActionIds(), "[registerLuaActionEvent] duplicate", "aid")
	    || registerKeys(actionPositionMap, action->getPositions(), action, describePosition)) {
		return true;
	}

	g_logger().warn("[{}] missing id/aid/uid/position for one script event, for script: {}", __FUNCTION__, g_scripts().getScriptInterface().getLoadingScriptName());
	return false;
}

ReturnValue Actions::canUse(const std::shared_ptr<Player> &player, const Position &pos) const {
	if (pos.x != 0xFFFF) {
		const Position &playerPos = player->getPosition();
		if (playerPos.z != pos.z) {
			return playerPos.z > pos.z ? RETURNVALUE_FIRSTGOUPSTAIRS : RETURNVALUE_FIRSTGODOWNSTAIRS;
		}

		if (!Position::areInRange<1, 1>(playerPos, pos)) {
			return RETURNVALUE_TOOFARAWAY;
		}
	}
	return RETURNVALUE_NOERROR;
}

ReturnValue Actions::canUse(const std::shared_ptr<Player> &player, const Position &pos, const std::shared_ptr<Item> &item) {
	const auto &action = getAction(item);
	if (action != nullptr) {
		return action->canExecuteAction(player, pos);
	}
	return RETURNVALUE_NOERROR;
}

ReturnValue Actions::canUseFar(const std::shared_ptr<Creature> &creature, const Position &toPos, bool checkLineOfSight, bool checkFloor) const {
	if (toPos.x == 0xFFFF) {
		return RETURNVALUE_NOERROR;
	}

	const Position &creaturePos = creature->getPosition();
	if (checkFloor && creaturePos.z != toPos.z) {
		return creaturePos.z > toPos.z ? RETURNVALUE_FIRSTGOUPSTAIRS : RETURNVALUE_FIRSTGODOWNSTAIRS;
	}

	if (!Position::areInRange<7, 5>(toPos, creaturePos)) {
		return RETURNVALUE_TOOFARAWAY;
	}

	if (checkLineOfSight && !g_game().canThrowObjectTo(creaturePos, toPos, checkFloor ? SightLine_CheckSightLineAndFloor : SightLine_CheckSightLine)) {
		return RETURNVALUE_CANNOTTHROW;
	}

	return RETURNVALUE_NOERROR;
}

std::shared_ptr<Action> Actions::getAction(const std::shared_ptr<Item> &item) {
	if (const auto worldAction = g_game().worldLayers().behaviors().action(item)) {
		return worldAction;
	}
	if (const auto iteratePositions = actionPositionMap.find(item->getPosition());
	    iteratePositions != actionPositionMap.end()) {
		if (const auto &tile = item->getTile()) {
			if (const auto &player = item->getHoldingPlayer();
			    player && item->getTopParent() == player) {
				g_logger().debug("[Actions::getAction] - The position only is valid for use item in the map, player name {}", player->getName());
				return nullptr;
			}

			return iteratePositions->second;
		}
	}

	if (item->hasAttribute(ItemAttribute_t::UNIQUEID)) {
		const auto it = uniqueItemMap.find(item->getAttribute<uint16_t>(ItemAttribute_t::UNIQUEID));
		if (it != uniqueItemMap.end()) {
			return it->second;
		}
	}

	if (item->hasAttribute(ItemAttribute_t::ACTIONID)) {
		const auto it = actionItemMap.find(item->getAttribute<uint16_t>(ItemAttribute_t::ACTIONID));
		if (it != actionItemMap.end()) {
			return it->second;
		}
	}

	const auto it = useItemMap.find(item->getID());
	if (it != useItemMap.end()) {
		return it->second;
	}

	// rune items
	return g_spells().getRuneSpell(item->getID());
}

ReturnValue Actions::internalUseItem(const std::shared_ptr<Player> &player, const Position &pos, uint8_t index, const std::shared_ptr<Item> &item, bool isHotkey) {
	if (const auto &door = item->getDoor()) {
		if (!door->canUse(player)) {
			return RETURNVALUE_CANNOTUSETHISOBJECT;
		}
	}

	auto itemId = item->getID();
	const ItemType &itemType = Item::items[itemId];
	auto transformTo = itemType.m_transformOnUse;
	const auto &action = getAction(item);
	if (g_game().worldLayers().behaviors().owns(item, "onUse")) {
		// A world-owned use never falls back to legacy AID/UID actions, even when the world binding is missing.
		const auto &worldAction = g_game().worldLayers().behaviors().action(item);
		return worldAction && worldAction->executeUse(player, item, pos, nullptr, pos, isHotkey) ? RETURNVALUE_NOERROR : RETURNVALUE_CANNOTUSETHISOBJECT;
	}
	if (!action && transformTo > 0 && itemId != transformTo) {
		if (g_game().transformItem(item, transformTo) == nullptr) {
			g_logger().warn("[{}] item with id {} failed to transform to item {}", __FUNCTION__, itemId, transformTo);
			return RETURNVALUE_CANNOTUSETHISOBJECT;
		}

		return RETURNVALUE_NOERROR;
	} else if (transformTo > 0 && action) {
		g_logger().warn("[{}] item with id {} already have action registered and cannot be use transformTo tag", __FUNCTION__, itemId);
	}

	if (action && action->hasFunction()) {
		if (action->executeUse(player, item, pos, nullptr, pos, isHotkey)) {
			return RETURNVALUE_NOERROR;
		}
		if (item->isRemoved()) {
			return RETURNVALUE_CANNOTUSETHISOBJECT;
		}
	}

	if (const auto &bed = item->getBed()) {
		if (!bed->canUse(player)) {
			return RETURNVALUE_CANNOTUSETHISOBJECT;
		}

		if (bed->trySleep(player)) {
			player->setBedItem(bed);
			g_game().sendOfflineTrainingDialog(player);
		}

		return RETURNVALUE_NOERROR;
	}

	if (const auto &container = item->getContainer()) {
		std::shared_ptr<Container> openContainer;

		// depot container
		if (const auto &depot = container->getDepotLocker()) {
			const auto &myDepotLocker = player->activateDepotLocker(depot->getDepotId());
			if (!myDepotLocker) {
				return RETURNVALUE_CANNOTUSETHISOBJECT;
			}
			myDepotLocker->setParent(depot->getParent()->getTile());
			openContainer = myDepotLocker;
		} else {
			openContainer = container;
		}

		// reward chest
		if (container->getRewardChest() != nullptr && container->getParent()) {
			if (!player->hasOtherRewardContainerOpen(container->getParent()->getContainer())) {
				player->removeEmptyRewards();
			}

			const auto &playerRewardChest = player->getRewardChest();
			if (playerRewardChest->empty()) {
				return RETURNVALUE_REWARDCHESTISEMPTY;
			}

			playerRewardChest->setParent(container->getParent()->getTile());
			for (const auto &[mapRewardId, reward] : player->rewardMap) {
				reward->setParent(playerRewardChest);
			}

			openContainer = playerRewardChest;
		}

		const auto rewardId = container->getAttribute<time_t>(ItemAttribute_t::DATE);
		// Reward container proxy created when the boss dies
		if (container->getID() == ITEM_REWARD_CONTAINER && !container->getReward()) {
			const auto &reward = player->getReward(rewardId, false);
			if (!reward) {
				return RETURNVALUE_THISISIMPOSSIBLE;
			}
			if (reward->empty()) {
				return RETURNVALUE_REWARDCONTAINERISEMPTY;
			}
			reward->setParent(container->getRealParent());
			openContainer = reward;
		}

		const uint32_t corpseOwner = container->getCorpseOwner();
		if (container->isRewardCorpse()) {
			// only players who participated in the fight can open the corpse
			if (player->getGroup()->id >= GROUP_TYPE_GAMEMASTER) {
				return RETURNVALUE_YOUCANTOPENCORPSEADM;
			}
			const auto &reward = player->getReward(rewardId, false);
			if (!reward) {
				return RETURNVALUE_YOUARENOTTHEOWNER;
			}
			if (reward->empty()) {
				return RETURNVALUE_REWARDCONTAINERISEMPTY;
			}
		} else if (corpseOwner != 0 && !player->canOpenCorpse(corpseOwner)) {
			return RETURNVALUE_YOUARENOTTHEOWNER;
		}

		// open/close container
		const int32_t oldContainerId = player->getContainerID(openContainer);
		if (oldContainerId != -1) {
			player->onCloseContainer(openContainer);
			player->closeContainer(oldContainerId);
		} else {
			container->clearLootHighlight();
			player->addContainer(index, openContainer);
			player->onSendContainer(openContainer);
		}

		return RETURNVALUE_NOERROR;
	}

	const ItemType &it = Item::items[item->getID()];
	if (it.canReadText) {
		if (it.canWriteText) {
			player->setWriteItem(item, it.maxTextLen);
			player->sendTextWindow(item, it.maxTextLen, true);
		} else {
			player->setWriteItem(nullptr);
			player->sendTextWindow(item, 0, false);
		}

		return RETURNVALUE_NOERROR;
	}

	return RETURNVALUE_CANNOTUSETHISOBJECT;
}

bool Actions::useItem(const std::shared_ptr<Player> &player, const Position &pos, uint8_t index, const std::shared_ptr<Item> &item, bool isHotkey) {
	const ItemType &it = Item::items[item->getID()];
	bool canTriggerExhaustion = it.triggerExhaustion();
	if (canTriggerExhaustion) {
		if (player->walkExhausted()) {
			player->sendCancelMessage(RETURNVALUE_YOUAREEXHAUSTED);
			return false;
		}
	}
	if (isHotkey) {
		const uint16_t subType = item->getSubType();
		showUseHotkeyMessage(player, item, player->getItemTypeCount(item->getID(), subType != item->getItemCount() ? subType : -1));
	}

	ReturnValue ret = internalUseItem(player, pos, index, item, isHotkey);
	if (ret != RETURNVALUE_NOERROR) {
		player->sendCancelMessage(ret);
		return false;
	}

	if (it.isRune() || it.type == ITEM_TYPE_POTION) {
		player->setNextPotionAction(OTSYS_TIME() + g_configManager().getNumber(ACTIONS_DELAY_INTERVAL));
	} else {
		player->setNextAction(OTSYS_TIME() + g_configManager().getNumber(ACTIONS_DELAY_INTERVAL));
	}

	// only send cooldown icon if it's an multi use item
	if (it.isMultiUse()) {
		player->sendUseItemCooldown(g_configManager().getNumber(ACTIONS_DELAY_INTERVAL));
	}
	return true;
}

bool Actions::useItemEx(const std::shared_ptr<Player> &player, const Position &fromPos, const Position &toPos, uint8_t toStackPos, const std::shared_ptr<Item> &item, bool isHotkey, const std::shared_ptr<Creature> &creature /* = nullptr*/) {
	const ItemType &it = Item::items[item->getID()];
	bool canTriggerExhaustion = it.triggerExhaustion();
	if (canTriggerExhaustion) {
		if (player->walkExhausted()) {
			player->sendCancelMessage(RETURNVALUE_YOUAREEXHAUSTED);
			return false;
		}
	}

	const std::shared_ptr<Action> action = getAction(item);
	if (action == nullptr) {
		player->sendCancelMessage(RETURNVALUE_CANNOTUSETHISOBJECT);
		return false;
	}

	ReturnValue ret = action->canExecuteAction(player, toPos);
	if (ret != RETURNVALUE_NOERROR) {
		player->sendCancelMessage(ret);
		return false;
	}

	if (isHotkey) {
		const uint16_t subType = item->getSubType();
		showUseHotkeyMessage(player, item, player->getItemTypeCount(item->getID(), subType != item->getItemCount() ? subType : -1));
	}

	if (!action->executeUse(player, item, fromPos, action->getTarget(player, creature, toPos, toStackPos), toPos, isHotkey)) {
		if (!action->hasOwnErrorHandler()) {
			player->sendCancelMessage(RETURNVALUE_CANNOTUSETHISOBJECT);
		}
		return false;
	}

	if (it.isRune() || it.type == ITEM_TYPE_POTION) {
		player->setNextPotionAction(OTSYS_TIME() + g_configManager().getNumber(EX_ACTIONS_DELAY_INTERVAL));
	} else {
		player->setNextAction(OTSYS_TIME() + g_configManager().getNumber(EX_ACTIONS_DELAY_INTERVAL));
	}

	if (it.isMultiUse()) {
		player->sendUseItemCooldown(g_configManager().getNumber(EX_ACTIONS_DELAY_INTERVAL));
	}
	return true;
}

void Actions::showUseHotkeyMessage(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, uint32_t count) {
	std::ostringstream ss;

	const ItemType &it = Item::items[item->getID()];
	if (!it.showCount) {
		ss << "Using one of " << item->getName() << "...";
	} else if (count == 1) {
		ss << "Using the last " << item->getName() << "...";
	} else {
		ss << "Using one of " << count << ' ' << item->getPluralName() << "...";
	}
	player->sendTextMessage(MESSAGE_HOTKEY_PRESSED, ss.str());
}

/*
 ================
 Action interface
 ================
*/

// Action constructor
Action::Action() = default;

ReturnValue Action::canExecuteAction(const std::shared_ptr<Player> &player, const Position &toPos) {
	if (!allowFarUse) {
		return g_actions().canUse(player, toPos);
	}

	return g_actions().canUseFar(player, toPos, checkLineOfSight, checkFloor);
}

std::shared_ptr<Thing> Action::getTarget(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &targetCreature, const Position &toPosition, uint8_t toStackPos) const {
	if (targetCreature != nullptr) {
		return targetCreature;
	}
	return g_game().internalGetThing(player, toPosition, toStackPos, 0, STACKPOS_USETARGET);
}

bool Action::executeUse(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item, const Position &fromPosition, const std::shared_ptr<Thing> &target, const Position &toPosition, bool isHotkey) {
	// onUse(player, item, fromPosition, target, toPosition, isHotkey)
	const auto describeCaller = [&player, &item] {
		return fmt::format("[Action::executeUse - Player {}, on item {}] ", player->getName(), item->getName());
	};
	return m_function.callForAnswer(describeCaller, player, item, fromPosition, UseTarget { target }, toPosition, isHotkey);
}
