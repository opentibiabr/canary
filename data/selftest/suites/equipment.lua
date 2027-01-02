-- The bonus of what a player wears, also when the time of the item ends. The values come from items.xml, so the tests only read the ids
-- that the items have there.

-- Both are for knights. The first has another form while nobody wears it, and the second does not.
local chargedRingId = 39178 -- charged spiritthorn ring
local enchantedHelmetId = 22130 -- enchanted werewolf helmet
local energyRingId = 3051
local backpackId = 2854
local skill = SKILL_AXE

-- The vocations come from the file of the client, and the bonuses from the crystals of Maeryn.
local werewolfHelmets = {
	{ id = 22127, bonus = "magic", vocation = VOCATION.ID.DRUID },
	{ id = 22128, bonus = SKILL_CLUB, vocation = VOCATION.ID.KNIGHT },
	{ id = 22129, bonus = SKILL_SWORD, vocation = VOCATION.ID.KNIGHT },
	{ id = 22130, bonus = SKILL_AXE, vocation = VOCATION.ID.KNIGHT },
	{ id = 22132, bonus = SKILL_DISTANCE, vocation = VOCATION.ID.PALADIN },
}

local function newKnight(t)
	local player = t:player()
	player:setVocation(VOCATION.ID.KNIGHT)
	player:setLevel(500)
	return player
end

-- Gives the item one more second, waits until it ends, and returns what is in its place.
local function waitForTheEnd(t, item, getItem)
	local spentId = ItemType(item:getId()):getDecayId()
	item:setAttribute(ITEM_ATTRIBUTE_DURATION, 1000)
	return t:waitUntil("the time of the item ends", 15000, function()
		local current = getItem()
		return current and current:getId() == spentId and current
	end)
end

SelfTest.suite("equipment", { description = "the bonus of worn items, and of items whose time ends" }, function(suite)
	local function testWorn(name, itemId, slot)
		suite:test(name, function(t)
			local player = newKnight(t)
			local before = player:getEffectiveSkillLevel(skill)
			local function getWorn()
				return player:getSlotItem(slot)
			end

			for round = 1, 2 do
				t:truthy(player:addItem(itemId, 1, false, 1, slot), "the player can wear the item")
				t:equal(getWorn():getId(), itemId)
				t:truthy(player:getEffectiveSkillLevel(skill) > before, "the item gives a bonus")

				local spent = waitForTheEnd(t, getWorn(), getWorn)
				t:equal(player:getEffectiveSkillLevel(skill), before, "after the end of item " .. round)

				spent:remove()
				t:equal(player:getEffectiveSkillLevel(skill), before, "without item " .. round)
			end
		end)
	end

	testWorn("a ring that expires takes its bonus away once", chargedRingId, CONST_SLOT_RING)
	testWorn("a helmet that expires takes its bonus away once", enchantedHelmetId, CONST_SLOT_HEAD)

	suite:test("a helmet that expires gives the speed of its new form", function(t)
		local player = newKnight(t)
		local before = player:getSpeed()
		t:truthy(player:addItem(enchantedHelmetId, 1, false, 1, CONST_SLOT_HEAD), "the player can wear the item")
		t:equal(player:getSpeed(), before)

		local spent = waitForTheEnd(t, player:getSlotItem(CONST_SLOT_HEAD), function()
			return player:getSlotItem(CONST_SLOT_HEAD)
		end)
		t:truthy(player:getSpeed() > before, "the new form gives speed")

		spent:remove()
		t:equal(player:getSpeed(), before)
	end)

	suite:test("an item that expires in the backpack changes no skill", function(t)
		local player = newKnight(t)
		local before = player:getEffectiveSkillLevel(skill)
		local backpack = player:addItem(backpackId, 1, false, 1, CONST_SLOT_BACKPACK)
		t:truthy(backpack, "the player can wear the backpack")

		waitForTheEnd(t, backpack:addItem(enchantedHelmetId, 1), function()
			return backpack:getItem(0)
		end)
		t:equal(player:getEffectiveSkillLevel(skill), before)
	end)

	suite:test("each werewolf helmet gives its bonus to its vocation only", function(t)
		local player = newKnight(t)
		local function getBonus(helmet)
			return helmet.bonus == "magic" and player:getMagicLevel() or player:getEffectiveSkillLevel(helmet.bonus)
		end

		for _, helmet in ipairs(werewolfHelmets) do
			player:setVocation(VOCATION.ID.MONK)
			t:falsy(player:addItem(helmet.id, 1, false, 1, CONST_SLOT_HEAD), "a monk cannot wear " .. helmet.id)

			player:setVocation(helmet.vocation)
			local before = getBonus(helmet)
			local worn = player:addItem(helmet.id, 1, false, 1, CONST_SLOT_HEAD)
			t:truthy(worn, "the vocation can wear " .. helmet.id)
			t:equal(getBonus(helmet), before + 1, "with " .. helmet.id)
			worn:remove()
			t:equal(getBonus(helmet), before, "without " .. helmet.id)
		end
	end)

	suite:test("a monk can wear the energy ring", function(t)
		local player = newKnight(t)
		player:setVocation(VOCATION.ID.MONK)
		t:truthy(player:addItem(energyRingId, 1, false, 1, CONST_SLOT_RING), "a monk can wear it")
		t:equal(player:getSlotItem(CONST_SLOT_RING):getId(), ItemType(energyRingId):getTransformEquipId())
	end)
end)
