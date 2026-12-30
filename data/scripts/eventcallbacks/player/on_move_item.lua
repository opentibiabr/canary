-- Players cannot throw items on teleports if set to true
local blockTeleportTrashing = true

local configPush = {
	maxItemsPerSeconds = 1,
	exhaustTime = 2000,
}

local pushDelay = {}

local function antiPush(player, item, count, fromPosition, toPosition, fromCylinder, toCylinder)
	if not player then
		return false
	end

	if toPosition.x == CONTAINER_POSITION then
		return true
	end

	local tile = Tile(toPosition)
	if not tile then
		player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
		return false
	end

	local playerId = player:getId()
	if not pushDelay[playerId] then
		pushDelay[playerId] = { items = 0, time = 0 }
	end

	pushDelay[playerId].items = pushDelay[playerId].items + 1

	local currentTime = systemTime()
	if pushDelay[playerId].time == 0 then
		pushDelay[playerId].time = currentTime
	elseif pushDelay[playerId].time == currentTime then
		pushDelay[playerId].items = pushDelay[playerId].items + 1
	elseif currentTime > pushDelay[playerId].time then
		pushDelay[playerId].time = 0
		pushDelay[playerId].items = 0
	end

	if pushDelay[playerId].items > configPush.maxItemsPerSeconds then
		pushDelay[playerId].time = currentTime + configPush.exhaustTime
	end

	if pushDelay[playerId].time > currentTime then
		player:sendCancelMessage("You can't move that item so fast.")
		return false
	end

	return true
end

local exhaust = {}

local callback = EventCallback("PlayerOnMoveItemBaseEvent")

function callback.playerOnMoveItem(player, item, count, fromPosition, toPosition, fromCylinder, toCylinder)
	if item:getActionId() == IMMOVABLE_ACTION_ID then
		player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
		return false
	end

	-- No move if tile item count > 20 items
	local tile = Tile(toPosition)
	if tile and tile:getItemCount() > 20 then
		player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
		return false
	end

	-- Players cannot throw items on teleports
	if blockTeleportTrashing and tile and toPosition.x ~= CONTAINER_POSITION then
		local thing = tile:getItemByType(ITEM_TYPE_TELEPORT)
		if thing then
			player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
			player:getPosition():sendMagicEffect(CONST_ME_POFF)
			return false
		end
	end

	-- SSA exhaust
	if toPosition.x == CONTAINER_POSITION and toPosition.y == CONST_SLOT_NECKLACE and item:getId() == ITEM_STONE_SKIN_AMULET then
		local playerId = player:getId()
		if exhaust[playerId] then
			player:sendCancelMessage(RETURNVALUE_YOUAREEXHAUSTED)
			return false
		end
		exhaust[playerId] = true
		addEvent(function(id)
			exhaust[id] = nil
		end, 2000, playerId)
		return true
	end

	local toTile = Tile(toCylinder:getPosition())
	if toTile then
		local topDownItem = toTile:getTopDownItem()
		if topDownItem then
			local topDownItemItemId = topDownItem:getId()
			if table.contains({ BATHTUB_EMPTY, BATHTUB_FILLED }, topDownItemItemId) then -- Bath tube
				return false
			elseif ItemType(topDownItemItemId):isPodium() then -- Podium
				player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
				player:getPosition():sendMagicEffect(CONST_ME_POFF)
				return false
			end
		end
	end

	-- Handle move items to the ground
	if toPosition.x ~= CONTAINER_POSITION then
		return true
	end

	-- Check two-handed weapons
	if item:getTopParent() == player and bit.band(toPosition.y, 0x40) == 0 then
		local itemType, moveItem = ItemType(item:getId())
		if bit.band(itemType:getSlotPosition(), SLOTP_TWO_HAND) ~= 0 and toPosition.y == CONST_SLOT_LEFT then
			moveItem = player:getSlotItem(CONST_SLOT_RIGHT)
			if moveItem and itemType:getWeaponType() == WEAPON_DISTANCE and ItemType(moveItem:getId()):isQuiver() then
				return true
			end
		elseif itemType:getWeaponType() == WEAPON_SHIELD and toPosition.y == CONST_SLOT_RIGHT then
			moveItem = player:getSlotItem(CONST_SLOT_LEFT)
			if moveItem and bit.band(ItemType(moveItem:getId()):getSlotPosition(), SLOTP_TWO_HAND) == 0 then
				return true
			end
		end

		if moveItem then
			local parent = item:getParent()
			if parent:getSize() == parent:getCapacity() then
				player:sendTextMessage(MESSAGE_FAILURE, Game.getReturnMessage(RETURNVALUE_CONTAINERNOTENOUGHROOM))
				return false
			end
			return moveItem:moveTo(parent)
		end
	end

	-- Reward System
	local containerThing = tile and tile:getItemByType(ITEM_TYPE_CONTAINER)
	if containerThing and toPosition.x == CONTAINER_POSITION then
		local containerId = toPosition.y - 64
		local container = player:getContainerById(containerId)
		if not container then
			return true
		end

		-- Do not let the player insert items into either the Reward Container or the Reward Chest
		local itemId = container:getId()
		if itemId == ITEM_REWARD_CONTAINER or itemId == ITEM_REWARD_CHEST then
			player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
			return false
		end

		-- The player also shouldn't be able to insert items into the boss corpse
		local tileCorpse = Tile(container:getPosition())
		if tileCorpse then
			for index, value in ipairs(tileCorpse:getItems() or {}) do
				if value:getAttribute(ITEM_ATTRIBUTE_CORPSEOWNER) == 2 ^ 31 - 1 and value:getName() == container:getName() then
					player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
					return false
				end
			end
		end
	end

	-- Do not let the player move the boss corpse.
	if item:getAttribute(ITEM_ATTRIBUTE_CORPSEOWNER) == 2 ^ 31 - 1 then
		player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
		return false
	end

	if tile then
		-- Players cannot throw items on reward chest
		if tile:getItemById(ITEM_REWARD_CHEST) then
			player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
			player:getPosition():sendMagicEffect(CONST_ME_POFF)
			return false
		end

		-- Trapdoor
		if tile:getItemById(370) then
			player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
			player:getPosition():sendMagicEffect(CONST_ME_POFF)
			return false
		end
	end

	if not antiPush(player, item, count, fromPosition, toPosition, fromCylinder, toCylinder) then
		return false
	end

	return true
end

-- Runs after the other callbacks of this event.
callback:priority(-100)
callback:register()
