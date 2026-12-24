-- Concoction persistence, effect, and cooldown regression tests.
-- Run from the repository root: lua tests/lua/test_concoctions.lua

local passed, failed, errors = 0, 0, {}

local function test(name, callback)
	local ok, err = pcall(callback)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		errors[#errors + 1] = { name = name, err = err }
	end
end

local function assertEqual(actual, expected, message)
	if actual ~= expected then
		error(message or string.format("expected %s, got %s", tostring(expected), tostring(actual)), 2)
	end
end

Concoction_KooldownAid = 36723
Concoction_StrikeEnhancement = 36724
Concoction_StaminaExtension = 36725
Concoction_CharmUpgrade = 36726
Concoction_WealthDuplex = 36727
Concoction_BestiaryBetterment = 36728
Concoction_FireResilience = 36729
Concoction_IceResilience = 36730
Concoction_EarthResilience = 36731
Concoction_EnergyResilience = 36732
Concoction_HolyResilience = 36733
Concoction_DeathResilience = 36734
Concoction_PhysicalResilience = 36735
Concoction_FireAmplification = 36736
Concoction_IceAmplification = 36737
Concoction_EarthAmplification = 36738
Concoction_EnergyAmplification = 36739
Concoction_HolyAmplification = 36740
Concoction_DeathAmplification = 36741
Concoction_PhysicalAmplification = 36742

CONDITION_ATTRIBUTES = 1
CONDITIONID_DEFAULT = 2
CONDITION_PARAM_SUBID = 3
CONDITION_PARAM_TICKS = 4
CONDITION_PARAM_SKILL_CRITICAL_HIT_CHANCE = 5
CONDITION_PARAM_CHARM_CHANCE_MODIFIER = 6
CONDITION_PARAM_ABSORB_FIREPERCENT = 7
CONDITION_PARAM_ABSORB_ICEPERCENT = 8
CONDITION_PARAM_ABSORB_EARTHPERCENT = 9
CONDITION_PARAM_ABSORB_ENERGYPERCENT = 10
CONDITION_PARAM_ABSORB_HOLYPERCENT = 11
CONDITION_PARAM_ABSORB_DEATHPERCENT = 12
CONDITION_PARAM_ABSORB_PHYSICALPERCENT = 13
CONDITION_PARAM_INCREASE_FIREPERCENT = 14
CONDITION_PARAM_INCREASE_ICEPERCENT = 15
CONDITION_PARAM_INCREASE_EARTHPERCENT = 16
CONDITION_PARAM_INCREASE_ENERGYPERCENT = 17
CONDITION_PARAM_INCREASE_HOLYPERCENT = 18
CONDITION_PARAM_INCREASE_DEATHPERCENT = 19
CONDITION_PARAM_INCREASE_PHYSICALPERCENT = 20
MESSAGE_EVENT_ADVANCE = 21
MESSAGE_FAILURE = 22

configKeys = {
	TIBIADROME_CONCOCTION_COOLDOWN = 1,
	TIBIADROME_CONCOCTION_DURATION = 2,
	TIBIADROME_CONCOCTION_TICK_TYPE = 3,
}

configManager = {
	getNumber = function(key)
		if key == configKeys.TIBIADROME_CONCOCTION_COOLDOWN then
			return 500
		end
		return 3600
	end,
	getString = function()
		return "experience"
	end,
}

Condition = function()
	return {
		setParameter = function() end,
	}
end

ItemType = function(itemId)
	return {
		getName = function()
			return "concoction " .. itemId
		end,
	}
end

Action = function()
	return {
		id = function() end,
		register = function() end,
	}
end

CreatureEvent = function()
	return {
		register = function() end,
	}
end

local scheduledEvents = {}
addEvent = function(callback, delay, ...)
	scheduledEvents[#scheduledEvents + 1] = { callback = callback, delay = delay, arguments = { ... } }
end

Player = function()
	return nil
end

Game = {
	getTimeInWords = function(value)
		return tostring(value) .. " seconds"
	end,
}

local concoctionNames = {
	"KooldownAid",
	"StaminaExtension",
	"StrikeEnhancement",
	"CharmUpgrade",
	"WealthDuplex",
	"BestiaryBetterment",
	"FireResilience",
	"IceResilience",
	"EarthResilience",
	"EnergyResilience",
	"HolyResilience",
	"DeathResilience",
	"PhysicalResilience",
	"FireAmplification",
	"IceAmplification",
	"EarthAmplification",
	"EnergyAmplification",
	"HolyAmplification",
	"DeathAmplification",
	"PhysicalAmplification",
}

Global = { Storage = { TibiaDrome = {} } }
for index, name in ipairs(concoctionNames) do
	Global.Storage.TibiaDrome[name] = {
		TimeLeft = 10000 + index * 2,
		LastActivatedAt = 10001 + index * 2,
	}
end

local function makePlayer()
	local storages = {}
	local effects = {}
	local cooldowns = {}
	local conditionsAdded = 0
	local stamina = 100
	local messages = {}

	local player = {}
	function player:getId()
		return 1
	end
	function player:getStorageValue(key)
		return storages[key] or -1
	end
	function player:setStorageValue(key, value)
		storages[key] = value
	end
	function player:updateConcoction(itemId, timeLeft)
		effects[itemId] = timeLeft > 0 and timeLeft or nil
	end
	function player:updateConcoctionCooldown(itemId, expiresAt)
		cooldowns[itemId] = expiresAt > 0 and expiresAt or nil
	end
	function player:addCondition()
		conditionsAdded = conditionsAdded + 1
	end
	function player:removeCondition() end
	function player:sendTextMessage(messageType, message)
		messages[#messages + 1] = { messageType = messageType, message = message }
	end
	function player:getStamina()
		return stamina
	end
	function player:setStamina(value)
		stamina = value
	end
	function player:clearSpellCooldowns() end

	return player, {
		storages = storages,
		effects = effects,
		cooldowns = cooldowns,
		conditionsAdded = function()
			return conditionsAdded
		end,
		stamina = function()
			return stamina
		end,
		messages = messages,
	}
end

local function makeItem(name)
	local removed = 0
	return {
		getName = function()
			return name
		end,
		remove = function(_, count)
			removed = removed + count
		end,
		removed = function()
			return removed
		end,
	}
end

local originalTime = os.time
local now = 1000
os.time = function()
	return now
end

dofile("data/libs/systems/concoctions.lua")
dofile("data/scripts/systems/concoctions.lua")

test("real catalog marks callback-only concoctions as instant", function()
	assertEqual(Concoction.find(Concoction.Ids.StaminaExtension):instant(), true)
	assertEqual(Concoction.find(Concoction.Ids.KooldownAid):instant(), true)
	assertEqual(Concoction.find(Concoction.Ids.StrikeEnhancement):instant(), false)
end)

test("login restores a wide active effect and its persisted cooldown", function()
	local concoction = Concoction.find(Concoction.Ids.StrikeEnhancement)
	local player, state = makePlayer()
	state.storages[concoction.timeLeftStorage] = 70000
	state.storages[concoction.lastActivatedAtStorage] = 900

	assertEqual(concoction:init(player, false), nil)
	assertEqual(state.effects[concoction.id], 70000)
	assertEqual(state.cooldowns[concoction.id], 1400)
	assertEqual(state.conditionsAdded(), 1)
end)

test("login discards an expired cooldown while restoring a live effect", function()
	local concoction = Concoction.find(Concoction.Ids.StrikeEnhancement)
	local player, state = makePlayer()
	state.storages[concoction.timeLeftStorage] = 120
	state.storages[concoction.lastActivatedAtStorage] = 100

	assertEqual(concoction:init(player, false), nil)
	assertEqual(state.effects[concoction.id], 120)
	assertEqual(state.cooldowns[concoction.id], nil)
	assertEqual(state.conditionsAdded(), 1)
end)

test("login clears stale instant duration without losing its cooldown", function()
	local concoction = Concoction.find(Concoction.Ids.StaminaExtension)
	local player, state = makePlayer()
	state.storages[concoction.timeLeftStorage] = 3600
	state.storages[concoction.lastActivatedAtStorage] = 900

	assertEqual(concoction:init(player, false), true)
	assertEqual(state.storages[concoction.timeLeftStorage], 0)
	assertEqual(state.effects[concoction.id], nil)
	assertEqual(state.cooldowns[concoction.id], 1400)
	assertEqual(state.conditionsAdded(), 0)
end)

test("activation persists effect and cooldown from one timestamp", function()
	now = 2000
	local concoction = Concoction.find(Concoction.Ids.StrikeEnhancement)
	local player, state = makePlayer()
	local item = makeItem("strike enhancement")

	concoction:activate(player, item)
	assertEqual(state.storages[concoction.timeLeftStorage], 3600)
	assertEqual(state.storages[concoction.lastActivatedAtStorage], 2000)
	assertEqual(state.effects[concoction.id], 3600)
	assertEqual(state.cooldowns[concoction.id], 2500)
	assertEqual(item.removed(), 1)
end)

test("instant activation publishes only its cooldown and enforces it", function()
	now = 3000
	local concoction = Concoction.find(Concoction.Ids.StaminaExtension)
	local player, state = makePlayer()
	local firstItem = makeItem("stamina extension")

	concoction:activate(player, firstItem)
	assertEqual(state.storages[concoction.timeLeftStorage], 0)
	assertEqual(state.effects[concoction.id], nil)
	assertEqual(state.cooldowns[concoction.id], 3500)
	assertEqual(state.stamina(), 160)
	assertEqual(firstItem.removed(), 1)

	now = 3100
	local secondItem = makeItem("stamina extension")
	assertEqual(concoction:activate(player, secondItem), true)
	assertEqual(secondItem.removed(), 0)
	assertEqual(state.cooldowns[concoction.id], 3500)
	assertEqual(state.messages[#state.messages].messageType, MESSAGE_FAILURE)
end)

os.time = originalTime

print(string.format("\n%d passed, %d failed", passed, failed))
if #errors > 0 then
	print("\nFailed tests:")
	for _, entry in ipairs(errors) do
		print(string.format("  FAIL: %s\n        %s", entry.name, entry.err))
	end
	os.exit(1)
end
