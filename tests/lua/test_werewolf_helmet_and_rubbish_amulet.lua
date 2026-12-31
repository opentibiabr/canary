-- Runs the scripts of the werewolf helmet and of the rubbish amulet with the real items.xml. The server around them is a stand-in.
-- Run from the repository root: lua tests/lua/test_werewolf_helmet_and_rubbish_amulet.lua

local function read(path)
	local file = assert(io.open(path, "rb"))
	local text = file:read("*a")
	file:close()
	return text
end

local items = read("data/items/items.xml")

local function itemBlock(id)
	return assert(items:match('<item id="' .. id .. '"[^/>]*>.-</item>'), "items.xml has no item " .. id)
end

local storages = setmetatable({}, {
	__index = function(self, key)
		local child = setmetatable({}, getmetatable(self))
		rawset(self, key, child)
		return child
	end,
})

local timers = {}
local function addEvent(callback, delay, ...)
	timers[#timers + 1] = { callback = callback, delay = delay, arguments = { ... } }
	return #timers
end

local function stopEvent(id)
	timers[id or 0] = timers[id or 0] and false
end

local function countTimers()
	local count = 0
	for _, timer in ipairs(timers) do
		count = count + (timer and 1 or 0)
	end
	return count
end

-- What the scripts keep after a reload.
local globals = setmetatable({}, { __index = _G })

-- Loads a script and returns the events that it registers.
local function load(path)
	local events = {}
	local function newEvent()
		local event = { ids = {} }
		function event:type(name)
			self.kind = name
		end
		function event:slot(name)
			assert(self.kind, "the server ignores a slot that comes before the type")
			self.slotName = name
		end
		function event:id(...)
			self.ids = { ... }
		end
		function event:register()
			events[#events + 1] = self
		end
		return event
	end
	local environment = setmetatable({ Action = newEvent, MoveEvent = newEvent, Storage = storages, addEvent = addEvent, stopEvent = stopEvent, Player = function() end, CONST_SLOT_NECKLACE = 2 }, { __index = globals, __newindex = globals })
	local chunk = assert(loadstring(read(path), "@" .. path))
	setfenv(chunk, environment)()
	return events
end

local werewolfHelmet = 22062
local enchantStorage = storages.Quest.U10_80.GrimvaleQuest.WereHelmetEnchant
local crystals = assert(load("data-otservbr-global/scripts/actions/object/moonlight_crystals.lua")[1])

-- The numbers that the NPC Maeryn keeps for each choice.
local maeryn = read("data-otservbr-global/npc/maeryn.lua")
local vocations = assert(loadstring("return " .. assert(maeryn:match("local vocations = (%b{})"))))()

local function enchant(choice)
	local given = {}
	local removed = 0
	local target = {
		itemid = werewolfHelmet,
		remove = function()
			removed = removed + 1
		end,
	}
	local crystal = {
		remove = function()
			removed = removed + 1
		end,
	}
	local player = {
		getStorageValue = function(_, storage)
			assert(storage == enchantStorage, "the script reads another storage")
			return choice
		end,
		addItem = function(_, id)
			given[#given + 1] = id
		end,
	}
	local wasUsed = crystals.onUse(player, crystal, nil, target)
	return wasUsed, given, removed
end

local promotions = { Sorcerer = "Master Sorcerer", Druid = "Elder Druid", Paladin = "Royal Paladin", Knight = "Elite Knight" }

for _, case in ipairs({
	{ name = "sorcerer", choice = vocations.sorcerer, attribute = "magiclevelpoints", vocation = "Sorcerer" },
	{ name = "druid", choice = vocations.druid, attribute = "magiclevelpoints", vocation = "Druid" },
	{ name = "paladin", choice = vocations.paladin, attribute = "skilldist", vocation = "Paladin" },
	{ name = "knight with a club", choice = vocations.knight.club, attribute = "skillclub", vocation = "Knight" },
	{ name = "knight with an axe", choice = vocations.knight.axe, attribute = "skillaxe", vocation = "Knight" },
	{ name = "knight with a sword", choice = vocations.knight.sword, attribute = "skillsword", vocation = "Knight" },
}) do
	local wasUsed, given, removed = enchant(assert(case.choice, case.name))
	assert(wasUsed == true and #given == 1 and removed == 2, case.name .. ": one helmet and one crystal become one helmet")

	local block = itemBlock(given[1])
	assert(block:find('name="enchanted werewolf helmet"', 1, true), case.name .. ": the item is not the enchanted helmet")
	assert(block:find('key="' .. case.attribute .. '" value="1"', 1, true), case.name .. ": the helmet has the bonus of another choice")
	local allowed = {}
	for entry in block:match('key="vocation" value="([^"]*)"'):gmatch("[^,]+") do
		allowed[entry:match("^%s*([^;]-)%s*$") or entry:match("^%s*([^;]-)%s*;")] = true
	end
	assert(allowed[case.vocation] and allowed[promotions[case.vocation]], case.name .. ": the helmet is for another vocation")
end

local wasUsed, given, removed = enchant(-1)
assert(wasUsed == false and #given == 0 and removed == 0, "without a choice nothing is spent")

-- The bonus of a helmet only works when its event is in the slot of the head.
for _, id in ipairs({ 22062, 22127, 22128, 22129, 22130, 22132, 50192 }) do
	assert(itemBlock(id):match('key="slot" value="([^"]*)"') == "head", "the helmet " .. id .. " has its event in another slot")
end

-- An event of items.xml wins over the one of a script in the same slot, so these items must not have one.
local amulets = { 25296, 25297 }
for _, id in ipairs(amulets) do
	assert(not itemBlock(id):find('value="moveevent"', 1, true), "items.xml hides the script of the amulet " .. id)
end
local kinds = {}
local amuletScript = "data-otservbr-global/scripts/quests/cults_of_tibia/movements_begin_task.lua"
for _, event in ipairs(load(amuletScript)) do
	kinds[event.kind] = event
	assert(event.slotName == "necklace", "the amulet only works around the neck")
	assert(event.ids[1] == amulets[1] and event.ids[2] == amulets[2])
end
assert(kinds.equip and kinds.deequip)

-- To wear the amulet again and again must not start one more timer each time, or it falls faster.
local wearer = {
	getId = function()
		return 1
	end,
	getStorageValue = function()
		return -1
	end,
}
local amulet = {
	getId = function()
		return amulets[1]
	end,
}
for _ = 1, 3 do
	assert(kinds.equip.onEquip(wearer, amulet, 2, false) == true)
end
assert(countTimers() == 1, "each time that a player wears the amulet starts one more timer")

for _, event in ipairs(load(amuletScript)) do
	if event.kind == "equip" then
		event.onEquip(wearer, amulet, 2, false)
	end
end
assert(countTimers() == 1, "a reload of the scripts forgets the timer that is running")

print("PASS: werewolf helmet choices and slots, rubbish amulet scripts")
