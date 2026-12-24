-- Loads every script that takes the flat part of its damage or healing from the player, with stubbed bindings, and
-- checks each formula the script registers: the level argument no longer feeds it and the flat value of the player does.
-- Run from the repository root: lua tests/lua/test_flat_damage_scripts.lua

-- Explicit and sorted: a script joins this check on purpose, together with a multiplier entry when it needs one.
local SCRIPTS = {
	"data/scripts/runes/avalanche.lua",
	"data/scripts/runes/explosion.lua",
	"data/scripts/runes/fireball.lua",
	"data/scripts/runes/great_fireball.lua",
	"data/scripts/runes/heavy_magic_missile.lua",
	"data/scripts/runes/holy_missile.lua",
	"data/scripts/runes/icicle.lua",
	"data/scripts/runes/intense_healing_rune.lua",
	"data/scripts/runes/light_magic_missile.lua",
	"data/scripts/runes/light_stone_shower.lua",
	"data/scripts/runes/lightest_missile.lua",
	"data/scripts/runes/stalagmite.lua",
	"data/scripts/runes/stone_shower.lua",
	"data/scripts/runes/sudden_death.lua",
	"data/scripts/runes/thunderstorm.lua",
	"data/scripts/runes/ultimate_healing_rune.lua",
	"data/scripts/spells/#example.lua",
	"data/scripts/spells/attack/apprentice's_strike.lua",
	"data/scripts/spells/attack/buzz.lua",
	"data/scripts/spells/attack/chill_out.lua",
	"data/scripts/spells/attack/death_strike.lua",
	"data/scripts/spells/attack/divine_grenade.lua",
	"data/scripts/spells/attack/divine_missile.lua",
	"data/scripts/spells/attack/energy_beam.lua",
	"data/scripts/spells/attack/energy_strike.lua",
	"data/scripts/spells/attack/energy_wave.lua",
	"data/scripts/spells/attack/eternal_winter.lua",
	"data/scripts/spells/attack/ethereal_spear.lua",
	"data/scripts/spells/attack/fire_wave.lua",
	"data/scripts/spells/attack/flame_strike.lua",
	"data/scripts/spells/attack/great_fire_wave.lua",
	"data/scripts/spells/attack/hells_core.lua",
	"data/scripts/spells/attack/ice_burst.lua",
	"data/scripts/spells/attack/ice_strike.lua",
	"data/scripts/spells/attack/ice_wave.lua",
	"data/scripts/spells/attack/lesser_ethereal_spear.lua",
	"data/scripts/spells/attack/lesser_front_sweep.lua",
	"data/scripts/spells/attack/mud_attack.lua",
	"data/scripts/spells/attack/physical_strike.lua",
	"data/scripts/spells/attack/rage_of_the_skies.lua",
	"data/scripts/spells/attack/scorch.lua",
	"data/scripts/spells/attack/strong_ethereal_spear.lua",
	"data/scripts/spells/attack/terra_burst.lua",
	"data/scripts/spells/attack/terra_strike.lua",
	"data/scripts/spells/attack/terra_wave.lua",
	"data/scripts/spells/healing/divine_healing.lua",
	"data/scripts/spells/healing/intense_healing.lua",
	"data/scripts/spells/healing/light_healing.lua",
	"data/scripts/spells/healing/mass_healing.lua",
	"data/scripts/spells/healing/mass_spirit_mend.lua",
	"data/scripts/spells/healing/restoration.lua",
	"data/scripts/spells/healing/spirit_mend.lua",
	"data/scripts/spells/healing/ultimate_healing.lua",
	"data/scripts/weapons/scripts/diamond_arrow.lua",
}

-- The one script of the list that must keep the level: this rune stops growing at level 20 and magic level 20, and the
-- flat value of the player has no such cap.
local LEVEL_CAPPED_SCRIPT = "data/scripts/runes/light_stone_shower.lua"
local LEVEL_CAP = 20
local MAGIC_LEVEL_CAP = 20

-- How far the minimum and the maximum move for each point of flat value. A script that adds the flat value once to
-- both ends moves both one to one and needs no entry. A number stands for both ends, a pair for the minimum and the
-- maximum. "grades" holds one entry for each Wheel of Destiny grade of the spell, "targets" one for the caster and one
-- for another player in the area.
local FLAT_GAIN = {
	-- The minimum is fixed at zero, so only the maximum carries the flat value.
	["data/scripts/runes/explosion.lua"] = { 0, 1 },
	-- The whole range, flat value included, is multiplied by 1.3, 1.6 or 2 for the grades one to three of the spell.
	["data/scripts/spells/attack/divine_grenade.lua"] = { grades = { [0] = 1, 1.3, 1.6, 2 } },
	-- Both ends are multiplied by 1.1 after the flat value is added.
	["data/scripts/spells/attack/lesser_front_sweep.lua"] = 1.1,
	-- The caster gets the plain range. The others get 90% to 110% of a sum that holds the flat value once.
	["data/scripts/spells/healing/mass_spirit_mend.lua"] = { targets = { 1, { 0.9, 1.1 } } },
	-- Every term of the formula, the flat value included, carries a factor of 1.4.
	["data/scripts/spells/healing/restoration.lua"] = 1.4,
}

-- Inputs differ from each other on purpose, so that a swapped argument changes the result.
local MAGIC_LEVEL = 37
local SKILL = 120
local ATTACK = 52
local ATTACK_FACTOR = 0.75
local DISTANCE_SKILL = 113
-- Low enough to sit under any level cap a formula could apply.
local LOW_LEVEL = 8
local HIGH_LEVEL = 5000
-- Neither a fifth of the low level nor a fifth of the high one.
local FLAT = 41
local FLAT_STEP = 100

local function near(actual, expected, label)
	assert(math.abs(actual - expected) < 1e-6, ("%s: expected %s, got %s"):format(label, expected, actual))
end

-- Reading anything a stub does not declare is an error, so a script that asks the player for something else, the
-- level above all, fails here instead of getting a made up number.
local function strict(stub, what)
	return setmetatable(stub, {
		__index = function(_, key)
			error(("the %s stub has no '%s', add it on purpose if a script needs it"):format(what, tostring(key)), 2)
		end,
	})
end

local function newPlayer(wheelGrade)
	local player = { flat = FLAT, flatReads = 0 }
	-- Flat damage and healing of the player, the value every listed formula has to take its level part from.
	function player:calculateFlatDamageHealing()
		self.flatReads = self.flatReads + 1
		return self.flat
	end
	-- Mass healing gets a creature and asks for the player behind it.
	function player:getPlayer()
		return self
	end
	-- Mass healing reads the magic level from the caster, its callback has no formula arguments.
	function player:getMagicLevel()
		return MAGIC_LEVEL
	end
	-- Diamond arrows scale with the distance skill of the shooter.
	function player:getEffectiveSkillLevel(skill)
		assert(skill == "SKILL_DISTANCE", "unexpected skill " .. tostring(skill))
		return DISTANCE_SKILL
	end
	-- Wheel of Destiny grade of a spell, read by Divine Grenade.
	function player:upgradeSpellsWOD(name)
		assert(name == "Divine Grenade", "unexpected spell " .. tostring(name))
		return wheelGrade
	end
	-- Mass healing skips wild monsters and their summons. The caster is also one of its targets and is neither.
	function player:getMaster()
		return nil
	end
	function player:isMonster()
		return false
	end
	return strict(player, "player")
end

-- Another player inside the healed area. Mass healing only asks whether it is a wild monster or the summon of one.
local function newAlly()
	local ally = {}
	function ally:getMaster()
		return nil
	end
	function ally:isMonster()
		return false
	end
	return strict(ally, "target")
end

local function loadChunk(path, env)
	local chunk = assert(loadfile(path, "t", env))
	if setfenv then
		setfenv(chunk, env)
	end
	return chunk
end

local function loadScript(path)
	local script = { path = path, callbacks = {}, heals = {}, env = {} }
	local env = script.env

	local function newCombat()
		local combat = {}
		-- The engine takes the global function of that name at this moment and clears the global. A callback that is
		-- registered before it is defined, or twice under one name, is never called on the server.
		function combat:setCallback(kind, name)
			local handler = rawget(env, name)
			assert(type(handler) == "function", ("%s: '%s' is not a global function when it is registered"):format(path, tostring(name)))
			env[name] = nil
			script.callbacks[#script.callbacks + 1] = { kind = kind, name = name, handler = handler, combat = self }
		end
		-- The combat type tells healing from damage.
		function combat:setParameter(key, value)
			if key == "COMBAT_PARAM_TYPE" then
				self.type = value
			end
		end
		function combat:setArea() end
		function combat:setOrigin() end
		return combat
	end
	-- Spell, rune and weapon objects only receive registration data at load time, so they accept every setter.
	local function newRegistration()
		return setmetatable({}, {
			__index = function()
				return function() end
			end,
		})
	end

	env.Combat = setmetatable({}, { __call = newCombat })
	env.Spell = newRegistration
	env.Weapon = newRegistration
	env.createCombatArea = function()
		return {}
	end
	-- Mass healing heals each target on its own instead of returning a range.
	env.doTargetCombatHealth = function(_, _, combatType, min, max)
		script.heals[#script.heals + 1] = { min, max, combatType }
	end
	-- Compared with the number the player returns as the grade of a spell.
	env.WHEEL_GRADE_NONE = 0
	setmetatable(env, {
		__index = function(_, key)
			local value = _G[key]
			if value ~= nil then
				return value
			end
			-- The other engine constants (COMBAT_PARAM_TYPE, CONST_ME_ICEAREA, ...) stand for their own name.
			if type(key) == "string" and key:match("^[A-Z][A-Z0-9_]*$") then
				return key
			end
			error(("unexpected global '%s'"):format(tostring(key)), 2)
		end,
	})

	-- The shared combat helpers come first, as on the server.
	loadChunk("data/libs/functions/combat.lua", env)()
	loadChunk(path, env)()
	return script
end

-- Calls one registered callback the way the engine does and returns the range it produces and its combat type.
local function range(script, callback, player, level, target, magicLevel)
	local label = script.path .. " " .. tostring(callback.name)
	local handler = callback.handler

	local min, max
	local combatType = callback.combat.type
	if callback.kind == "CALLBACK_PARAM_LEVELMAGICVALUE" then
		min, max = handler(player, level, magicLevel or MAGIC_LEVEL)
	elseif callback.kind == "CALLBACK_PARAM_SKILLVALUE" then
		min, max = handler(player, SKILL, ATTACK, ATTACK_FACTOR)
	elseif callback.kind == "CALLBACK_PARAM_TARGETCREATURE" then
		script.heals = {}
		handler(player, target)
		assert(#script.heals == 1, label .. ": expected one heal for the target, got " .. #script.heals)
		min, max, combatType = script.heals[1][1], script.heals[1][2], script.heals[1][3]
	else
		error(label .. ": unknown callback kind " .. tostring(callback.kind))
	end
	assert(type(min) == "number" and type(max) == "number", label .. ": the callback produced no range")
	assert(type(combatType) == "string", label .. ": the combat has no type")
	return min, max, combatType
end

-- Gain of the minimum and of the maximum for one grade and one target of a script.
local function flatGain(path, grade, targetIndex)
	local gain = FLAT_GAIN[path] or 1
	if type(gain) == "table" and gain.grades then
		gain = gain.grades[grade]
	end
	if type(gain) == "table" and gain.targets then
		gain = gain.targets[targetIndex]
	end
	if type(gain) == "table" then
		return gain[1], gain[2]
	end
	return gain, gain
end

local function absoluteAverage(min, max)
	return math.abs(min + max) / 2
end

local function checkFlatScript(script)
	local entry = FLAT_GAIN[script.path]
	local grades = type(entry) == "table" and entry.grades or { [0] = true }

	for _, callback in ipairs(script.callbacks) do
		for grade in pairs(grades) do
			local player = newPlayer(grade)
			-- Formula callbacks have no target. Mass healing is checked on the caster and on another player, because a
			-- script may heal the two with different formulas.
			local targets = { player }
			if callback.kind == "CALLBACK_PARAM_TARGETCREATURE" then
				targets[2] = newAlly()
			end

			for index, target in ipairs(targets) do
				local label = ("%s %s (grade %d, target %d)"):format(script.path, callback.name, grade, index)
				local min, max, combatType = range(script, callback, player, LOW_LEVEL, target)
				assert(math.abs(min) <= math.abs(max), label .. ": the minimum is larger than the maximum")

				-- Skill and target callbacks get no level argument: they could only read it from the player, whose stub
				-- has no level to give.
				if callback.kind == "CALLBACK_PARAM_LEVELMAGICVALUE" then
					local highMin, highMax = range(script, callback, player, HIGH_LEVEL, target)
					near(highMin, min, label .. ": the minimum follows the level argument")
					near(highMax, max, label .. ": the maximum follows the level argument")
				end

				player.flat = FLAT + FLAT_STEP
				local raisedMin, raisedMax = range(script, callback, player, LOW_LEVEL, target)
				player.flat = FLAT
				-- Healing is a positive range and damage a negative one, so more flat value moves them opposite ways.
				local direction = combatType == "COMBAT_HEALING" and 1 or -1
				local minGain, maxGain = flatGain(script.path, grade, index)
				near(direction * (raisedMin - min), FLAT_STEP * minGain, label .. ": gain of the minimum for " .. FLAT_STEP .. " more flat value")
				near(direction * (raisedMax - max), FLAT_STEP * maxGain, label .. ": gain of the maximum for " .. FLAT_STEP .. " more flat value")
			end
		end
	end
end

local function checkLevelCappedScript(script)
	for _, callback in ipairs(script.callbacks) do
		local label = script.path .. " " .. tostring(callback.name)
		assert(callback.kind == "CALLBACK_PARAM_LEVELMAGICVALUE", label .. ": expected a level and magic level formula")

		local player = newPlayer(0)
		local min, max = range(script, callback, player, LEVEL_CAP)
		local highMin, highMax = range(script, callback, player, HIGH_LEVEL)
		near(highMin, min, label .. ": the minimum grows above the level cap")
		near(highMax, max, label .. ": the maximum grows above the level cap")

		-- The inputs above use a magic level over the cap, so the range at the cap itself has to be the same.
		local cappedMin, cappedMax = range(script, callback, player, LEVEL_CAP, nil, MAGIC_LEVEL_CAP)
		near(cappedMin, min, label .. ": the minimum grows above the magic level cap")
		near(cappedMax, max, label .. ": the maximum grows above the magic level cap")

		player.flat = FLAT + FLAT_STEP
		local raisedMin, raisedMax = range(script, callback, player, LEVEL_CAP)
		near(raisedMin, min, label .. ": the minimum follows the flat value")
		near(raisedMax, max, label .. ": the maximum follows the flat value")
		assert(player.flatReads == 0, label .. ": reads the flat value of the player")

		-- Below the cap the level still counts, a fifth of a point for each level.
		local lowMin, lowMax = range(script, callback, player, LEVEL_CAP - 10)
		near(absoluteAverage(min, max) - absoluteAverage(lowMin, lowMax), 10 / 5, label .. ": gain of the average for ten levels below the cap")
	end
end

local listed = {}
local callbackCount = 0
for index, path in ipairs(SCRIPTS) do
	assert(index == 1 or SCRIPTS[index - 1] < path, "the script list is not sorted or repeats an entry at " .. path)
	listed[path] = true

	local script = loadScript(path)
	assert(#script.callbacks > 0, path .. ": registers no combat callback")
	callbackCount = callbackCount + #script.callbacks
	if path == LEVEL_CAPPED_SCRIPT then
		checkLevelCappedScript(script)
	else
		checkFlatScript(script)
	end
end

assert(listed[LEVEL_CAPPED_SCRIPT], LEVEL_CAPPED_SCRIPT .. " is missing from the script list")
for path in pairs(FLAT_GAIN) do
	assert(listed[path], path .. " has a gain entry but is missing from the script list")
end

print(("flat damage scripts: ok (%d scripts, %d callbacks)"):format(#SCRIPTS, callbackCount))
