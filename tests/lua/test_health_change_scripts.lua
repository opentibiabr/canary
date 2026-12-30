-- Run from the repository root: luajit tests/lua/test_health_change_scripts.lua
-- Loads the production scripts of onHealthChange. The amounts are never negative and the type tells damage from healing.

-- Answers every call, index and arithmetic with itself, for the parts of the server that the scripts use only while they load.
local answers = {}
local anything = setmetatable({}, answers)
for _, operation in ipairs({ "__index", "__call", "__add", "__sub", "__mul", "__div" }) do
	answers[operation] = function()
		return anything
	end
end

COMBAT_PHYSICALDAMAGE = 0
COMBAT_FIREDAMAGE = 1
COMBAT_EARTHDAMAGE = 2
COMBAT_ENERGYDAMAGE = 3
COMBAT_HEALING = 7
COMBAT_ICEDAMAGE = 9
COMBAT_DEATHDAMAGE = 11
COMBAT_NONE = 255

local events = {}
CreatureEvent = function(name)
	local event = { register = function() end }
	events[name] = event
	return event
end

local createdItems, createdMonsters, scheduled, horrors = {}, {}, {}, {}
Game = {
	createItem = function(id)
		createdItems[#createdItems + 1] = id
	end,
	createMonster = function(name)
		createdMonsters[#createdMonsters + 1] = name
		return anything
	end,
	getStorageValue = function()
		return 0
	end,
	setStorageValue = function() end,
	getSpectators = function()
		local found = {}
		for _, horror in ipairs(horrors) do
			if horror.position == "center" then
				found[#found + 1] = horror
			end
		end
		return found
	end,
}
addEvent = function(callback)
	scheduled[#scheduled + 1] = callback
end
Monster = setmetatable({}, {
	__call = function(self, id)
		return self.byId and self.byId[id]
	end,
})
Player, MonsterType, GlobalStorage = {}, {}, { UglyMonster = 1 }
hpCompartilhada = false
logger = { trace = function() end, debug = function() end, error = error }
setmetatable(_G, {
	__index = function()
		return anything
	end,
})

local scripts = "data-otservbr-global/scripts/"
dofile("data/libs/functions/monster.lua")
dofile("data-otservbr-global/lib/quests/soul_war.lua")
dofile(scripts .. "quests/soul_war/soul_war_mechanics.lua")
dofile(scripts .. "creaturescripts/monster/invulnerable.lua")
dofile(scripts .. "creaturescripts/monster/grand_master_oberon_immunity.lua")
dofile(scripts .. "creaturescripts/monster/shared_life.lua")
dofile(scripts .. "quests/cults_of_tibia/creaturescripts_sandking.lua")
dofile(scripts .. "quests/cults_of_tibia/creaturescripts_zarcorix_reflect_damage.lua")
dofile(scripts .. "quests/forgotten_knowledge/creaturescripts_dragon_egg.lua")
dofile(scripts .. "quests/grave_danger_quest/cobra_bastion/creaturescripts_ugly_monster.lua")
dofile(scripts .. "quests/the_dream_courts_quest/creaturescripts_facelessBane.lua")
dofile(scripts .. "quests/the_secret_library_quest/library_area/creaturescripts_mazzinor.lua")

local spawned, stages = 0, 0
Encounter = function()
	return setmetatable({
		spawnMonsters = function()
			spawned = spawned + 1
		end,
		nextStage = function()
			stages = stages + 1
		end,
	}, answers)
end
dofile(scripts .. "quests/cradle_of_monsters/the_monster_fight.lua")
dofile(scripts .. "quests/primal_ordeal_quest/magma_bubble_fight.lua")

_G.GlobalBosses = { [50] = {} }
dofile("data/scripts/systems/reward_chest.lua")

local nextId = 100
local function creature(name, isPlayer, health, maxHealth)
	nextId = nextId + 1
	local self = { id = nextId, name = name, health = health or 1000, max = maxHealth or health or 1000, storage = {} }
	setmetatable(self, { __index = Monster })
	function self:getId()
		return self.id
	end
	function self:getName()
		return self.name
	end
	function self:isPlayer()
		return isPlayer
	end
	function self:isMonster()
		return not isPlayer
	end
	function self:getPlayer()
		return isPlayer and self or nil
	end
	function self:getHealth()
		return self.health
	end
	function self:getMaxHealth()
		return self.max
	end
	-- As the server does: a creature with no health does not change any more
	function self:addHealth(amount)
		if self.health > 0 then
			self.health = math.max(0, math.min(self.max, self.health + amount))
			self.killed = self.health == 0
		end
	end
	function self:setHealth(value)
		self.health = math.min(value, self.max)
	end
	function self:getStorageValue(key)
		return self.storage[key] or -1
	end
	function self:setStorageValue(key, value)
		self.storage[key] = value
	end
	function self:getPosition()
		return self.position or anything
	end
	function self:teleportTo(position)
		self.position = position
	end
	function self:remove()
		self.removed = true
	end
	function self:say() end
	return self
end

local function hit(event, target, attacker, primary, primaryType, secondary, secondaryType)
	return { events[event].onHealthChange(target, attacker, primary, primaryType, secondary or 0, secondaryType or COMBAT_NONE, 5) }
end

local function expect(result, primary, primaryType, secondary, secondaryType, message)
	local expected = { primary, primaryType, secondary or 0, secondaryType or COMBAT_NONE }
	for i = 1, 4 do
		assert(result[i] == expected[i], ("%s: value %d is %s, expected %s"):format(message, i, tostring(result[i]), tostring(expected[i])))
	end
end

-- Reflection: the player loses health, the boss still takes the hit, and a hit without an attacker is no error
for _, case in ipairs({
	{ "Goshnar's-Malice", "Goshnar's Malice", COMBAT_DEATHDAMAGE, 850 },
	{ "Goshnar's-Malice", "Goshnar's Malice", COMBAT_FIREDAMAGE, 950 },
	{ "SoulCageHealthChange", "Soul Cage", COMBAT_FIREDAMAGE, 985 },
	{ "YalahariHealth", "Zarcorix Of Yalahar", COMBAT_FIREDAMAGE, 850 },
	{ "SandHealth", "Sand Vortex", COMBAT_FIREDAMAGE, 850 },
}) do
	local event, name, combatType, health = unpack(case)
	local player = creature("Player", true)
	expect(hit(event, creature(name), player, 100, combatType, 50, COMBAT_PHYSICALDAMAGE), 100, combatType, 50, COMBAT_PHYSICALDAMAGE, event)
	assert(player.health == health, event .. " must reflect the damage, health is " .. player.health)
	hit(event, creature(name), player, 100, COMBAT_HEALING)
	assert(player.health == health, event .. " must not reflect healing")
	expect(hit(event, creature(name), nil, 100, combatType), 100, combatType, 0, COMBAT_NONE, event .. " without attacker")
end
expect(hit("GoshnarsCrueltyBuff", creature("Goshnar's Cruelty"), nil, 100, COMBAT_FIREDAMAGE), 100, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "cruelty")

-- Cloak of Terror bleeds when a player hurts it
Tile = function()
	return {
		getItemById = function() end,
		getTopCreature = function()
			for _, horror in ipairs(horrors) do
				if horror.position == "side" then
					return horror
				end
			end
		end,
	}
end
hit("CloakOfTerrorHealthLoss", creature("Cloak of Terror"), creature("Rat"), 100, COMBAT_FIREDAMAGE, 50, COMBAT_ICEDAMAGE)
hit("CloakOfTerrorHealthLoss", creature("Cloak of Terror"), creature("Player", true), 100, COMBAT_HEALING)
assert(#createdItems == 0, "only the damage of a player makes it bleed")
hit("CloakOfTerrorHealthLoss", creature("Cloak of Terror"), creature("Player", true), 100, COMBAT_FIREDAMAGE)
assert(createdItems[1] == 33854, "the damage of a player makes it bleed")

-- Events that block the change
for _, event in ipairs({ "monster.invulnerable", "OberonImmunity" }) do
	expect(hit(event, creature("Boss"), nil, 100, COMBAT_FIREDAMAGE, 5, COMBAT_ICEDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_ICEDAMAGE, event)
end

-- The phase changes with the hit that crosses half of the health, not with healing
local doctor = creature("Doctor Marrow", false, 600, 1000)
expect(hit("fight.the-monster.DoctorMarrowHealth", doctor, nil, 200, COMBAT_HEALING), 200, COMBAT_HEALING, 0, COMBAT_NONE, "doctor heal")
expect(hit("fight.the-monster.DoctorMarrowHealth", doctor, nil, 99, COMBAT_FIREDAMAGE), 99, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "doctor hit")
assert(stages == 0 and not doctor.removed)
expect(hit("fight.the-monster.DoctorMarrowHealth", doctor, nil, 60, COMBAT_FIREDAMAGE, 40, COMBAT_ICEDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_ICEDAMAGE, "doctor phase")
assert(stages == 1 and doctor.removed)

local endOfDays = creature("The End of Days", false, 600, 1000)
hit("fight.magma-bubble.TheEndOfDaysHealth", endOfDays, nil, 200, COMBAT_HEALING)
assert(spawned == 0 and endOfDays.health == 600)
expect(hit("fight.magma-bubble.TheEndOfDaysHealth", endOfDays, nil, 100, COMBAT_FIREDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "end of days")
assert(spawned == 1 and endOfDays.health == 1000)

-- Shared life: a hit lowers the others too, and a fatal one kills them
local function sharedGroup(id)
	Monster.byId = {}
	local group = {}
	for i = 1, 3 do
		group[i] = creature("The Sandking Fake", false, 500, 1000)
		Monster.byId[group[i].id] = group[i]
		group[i]:beginSharedLife(id)
	end
	return group
end
local group = sharedGroup(1)
hit("SharedLife", group[1], nil, 100, COMBAT_FIREDAMAGE, 50, COMBAT_ICEDAMAGE)
assert(group[2].health == 350 and group[3].health == 350, "the others lose the same health")
hit("SharedLife", group[1], nil, 50, COMBAT_HEALING)
assert(group[2].health == 400, "the others are healed too")
group = sharedGroup(2)
hit("SharedLife", group[1], nil, 500, COMBAT_FIREDAMAGE)
assert(group[2].killed and group[3].killed, "a fatal hit kills the others")
group = sharedGroup(3)
hit("SharedLife", group[1], nil, 300, COMBAT_FIREDAMAGE, 300, COMBAT_ICEDAMAGE)
assert(group[2].killed and group[3].killed, "a hit that is fatal with both parts kills the others")

-- An element that heals the boss
for name, combatType in pairs({ Maxxenius = COMBAT_ENERGYDAMAGE, Alptramun = COMBAT_DEATHDAMAGE, Plagueroot = COMBAT_EARTHDAMAGE }) do
	local boss = creature(name, false, 500, 1000)
	expect(hit("facelessHealth", boss, nil, 100, combatType, 7, COMBAT_FIREDAMAGE), 0, combatType, 7, COMBAT_FIREDAMAGE, name)
	assert(boss.health == 600, name .. " is healed by its element")
	expect(hit("facelessHealth", boss, nil, 100, COMBAT_FIREDAMAGE), 100, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, name)
end

-- Nothing ends the event of Mazzinor, so its damage has to hurt
local mazzinor = creature("Mazzinor", false, 500, 1000)
expect(hit("mazzinorHealth", mazzinor, nil, 100, COMBAT_FIREDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "mazzinor")
assert(mazzinor.health == 400)
hit("mazzinorHealth", mazzinor, nil, 100, COMBAT_HEALING)
assert(mazzinor.health == 500)

-- Fire warms the dragon egg. A second eruption while the horrors are swapped must not remove the boss
Position = function(x, y)
	return y == 31071 and "side" or anything
end
local eruptions = 0
doTargetCombatHealth = function(_, target, combatType, amount)
	assert(combatType == COMBAT_ICEDAMAGE)
	eruptions = eruptions + 1
	target:addHealth(amount)
end
local solid, melting = creature("Solid Frozen Horror", false, 1000), creature("Melting Frozen Horror", false, 1000)
solid.position, melting.position = "center", "side"
horrors = { solid, melting }
local egg = creature("Dragon Egg", false, 500, 5000)
scheduled = {}
expect(hit("DragonEggHealthChange", egg, nil, 1000, COMBAT_FIREDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "egg")
assert(egg.health == 1500 and eruptions == 0, "fire heals the egg")
expect(hit("DragonEggHealthChange", egg, creature("Player", true), 1000, COMBAT_FIREDAMAGE), 0, COMBAT_FIREDAMAGE, 0, COMBAT_NONE, "egg hit by a player")
assert(egg.health == 1500 and eruptions == 0, "the server already healed the egg for a hit with an attacker")
hit("DragonEggHealthChange", egg, nil, 4000, COMBAT_FIREDAMAGE)
assert(egg.health == 500 and eruptions == 1 and melting.position == "center" and solid.position == "side")
hit("DragonEggHealthChange", egg, nil, 5000, COMBAT_FIREDAMAGE)
assert(eruptions == 2 and #scheduled == 1, "the second eruption must not plan another return")
expect(hit("DragonEggHealthChange", egg, nil, 100, COMBAT_HEALING), 0, COMBAT_HEALING, 0, COMBAT_NONE, "egg healing")
assert(egg.health == 400, "healing cools the egg")
horrors = {}
hit("DragonEggHealthChange", egg, nil, 5000, COMBAT_FIREDAMAGE)
assert(#scheduled == 1, "an egg without the horrors is no error")

-- A big hit can call the Ugly Monster
local random = math.random
math.random = function()
	return 100
end
createdMonsters = {}
hit("UglyMonsterSpawn", creature("Gaffir"), nil, 100, COMBAT_FIREDAMAGE)
assert(#createdMonsters == 0)
hit("UglyMonsterSpawn", creature("Gaffir"), nil, 101, COMBAT_FIREDAMAGE)
assert(createdMonsters[1] == "Ugly Monster")
math.random = random

-- Reward chest: the damage taken from the boss counts up
local fighter = creature("Player", true)
local stats = { bossId = 50, damageIn = 0, healing = 0 }
function fighter:inBossFight()
	return stats
end
local rewardBoss = creature("Boss")
rewardBoss.id = 50
hit("BossParticipation", fighter, rewardBoss, 100, COMBAT_FIREDAMAGE)
hit("BossParticipation", fighter, rewardBoss, 20, COMBAT_FIREDAMAGE)
assert(stats.damageIn == 120)

print("Health change script tests passed")
