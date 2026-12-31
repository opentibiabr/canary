-- The movement events of real items and scripts: what a player wears, and a trap on the floor. The values come from items.xml, so the
-- tests only have the ids. What happens when the time of a worn item ends is not here.

local backpackId = 2854

-- Each one has two forms: "packed" is the item while nobody wears it. The server gives the ring and the boots back as another item, and
-- it only changes the id of the amulet.
local swordRing = { packed = 3091, worn = 3094, slot = CONST_SLOT_RING }
local werewolfAmulet = { packed = 22061, worn = 22134, slot = CONST_SLOT_NECKLACE }
local softBoots = { packed = 6529, worn = 3549, slot = CONST_SLOT_FEET }

local trapId, closedTrapId = 3482, 3481

-- A knight with this item in an empty backpack.
local function newWearer(t, equipment)
	local player = t:player()
	player:setVocation(VOCATION.ID.KNIGHT)
	player:setLevel(500)
	for _, slot in ipairs({ CONST_SLOT_BACKPACK, equipment.slot }) do
		local item = player:getSlotItem(slot)
		if item then
			item:remove()
		end
	end
	local backpack = player:addItem(backpackId, 1, false, 1, CONST_SLOT_BACKPACK)
	t:truthy(backpack, "the player has a backpack")
	t:truthy(backpack:addItem(equipment.packed, 1), "the item is in the backpack")
	return player, backpack
end

-- Wears the item of the backpack, takes it off and wears it again. The function receives if it is worn now.
local function wearTwice(t, equipment, check)
	local player, backpack = newWearer(t, equipment)
	check(player, false)
	for round = 1, 2 do
		t:equal(backpack:getItem(0):moveToSlot(player, equipment.slot), true, "the player can wear the item")
		t:equal(player:getSlotItem(equipment.slot):getId(), equipment.worn, "worn, round " .. round)
		check(player, true)

		t:equal(player:getSlotItem(equipment.slot):moveTo(backpack), true, "the player can take the item off")
		t:equal(player:getSlotItem(equipment.slot), nil)
		t:equal(backpack:getItem(0):getId(), equipment.packed, "taken off, round " .. round)
		check(player, false)
	end
end

SelfTest.suite("move-events", { description = "what a player wears, a trap, and what a registration refuses" }, function(suite)
	suite:test("a sword ring gives its skill only while it is worn", function(t)
		local before
		wearTwice(t, swordRing, function(player, isWorn)
			local skill = player:getEffectiveSkillLevel(SKILL_SWORD)
			before = before or skill
			if isWorn then
				t:truthy(skill > before, "the ring gives a bonus")
			else
				t:equal(skill, before)
			end
		end)
	end)

	suite:test("a werewolf amulet changes its form when it is worn", function(t)
		local before
		wearTwice(t, werewolfAmulet, function(player)
			local skill = player:getEffectiveSkillLevel(SKILL_SWORD)
			before = before or skill
			t:equal(skill, before)
		end)
	end)

	suite:test("soft boots regenerate only while they are worn", function(t)
		wearTwice(t, softBoots, function(player, isWorn)
			-- The condition of an item has the slot as its id.
			t:equal(player:getCondition(CONDITION_REGENERATION, softBoots.slot) ~= nil, isWorn)
		end)
	end)

	-- A free place that has no trap when the test ends.
	local function placeForTrap(t)
		local position = t:place()
		t:cleanup(function()
			for _, id in ipairs({ trapId, closedTrapId }) do
				local trap = Tile(position):getItemById(id)
				if trap then
					trap:remove()
				end
			end
		end)
		return position
	end

	suite:test("a trap hurts who steps on it and closes once", function(t)
		local monster = t:monster()
		local position = placeForTrap(t)
		t:truthy(Game.createItem(trapId, 1, position), "the trap is there")
		t:equal(monster:teleportTo(position), true)
		t:waitUntil("the trap closes", 5000, function()
			return Tile(position):getItemById(closedTrapId)
		end)
		t:equal(Tile(position):getItemById(trapId), nil)
		t:truthy(monster:getHealth() < 1000, "the trap hurts")
	end)

	suite:test("a trap that leaves its place closes", function(t)
		local position, newPosition = placeForTrap(t), placeForTrap(t)
		local trap = Game.createItem(trapId, 1, position)
		t:truthy(trap, "the trap is there")
		t:equal(trap:moveTo(newPosition), true)
		t:equal(Tile(position):getItemById(trapId), nil)
		t:equal(Tile(newPosition):getItemById(trapId), nil)
		t:truthy(Tile(newPosition):getItemById(closedTrapId), "the trap is closed")
	end)

	suite:test("an event without a type or without its function is refused", function(t)
		t:expectLog("missing type for script")
		t:expectLog("[MoveEvent::bindFunction] Failed to load event")
		t:expectLog("missing function for script")
		t:main(function()
			local withoutType = MoveEvent()
			withoutType:id(trapId)
			t:equal(withoutType:register(), false, "without a type")

			local withoutFunction = MoveEvent()
			withoutFunction.onStepIn = nil
			withoutFunction:id(trapId)
			t:equal(withoutFunction:register(), false, "with a function that does not exist")
		end)
	end)

	suite:test("an item keeps its first event of each kind", function(t)
		t:expectLog("duplicate move event found: " .. trapId)
		t:expectLog("missing id, aid, uid or position for script")
		t:main(function()
			local second = MoveEvent()
			second.onStepIn = function()
				return true
			end
			second:id(trapId)
			t:equal(second:register(), false)
		end)
	end)
end)
