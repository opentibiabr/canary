-- Loads the real spell scripts with stubbed bindings and checks the published values of the 2026 vocation adjustments.
-- Run from the repository root: lua tests/lua/test_vocation_adjustment_spells.lua
local FLAT = 25

local function loadScript(path)
	local combat = { callbacks = {}, parameters = {} }
	local spell = { properties = {} }
	local env = { challenged = {} }
	setmetatable(env, {
		__index = function(_, key)
			return _G[key] or key
		end,
	})
	function combat:setParameter(key, value)
		self.parameters[key] = value
	end
	function combat:setCallback(key, name)
		self.callbacks[key] = name
	end
	function combat:setArea() end
	function combat:setOrigin() end
	function combat:execute()
		return true
	end
	setmetatable(spell, {
		__index = function(_, key)
			return function(self, ...)
				self.properties[key] = { ... }
			end
		end,
	})
	env.Combat = setmetatable({}, {
		__call = function()
			return combat
		end,
	})
	env.Spell = function()
		return spell
	end
	env.Weapon = function()
		return setmetatable({}, {
			__index = function()
				return function() end
			end,
		})
	end
	env.createCombatArea = function()
		return {}
	end
	env.doChallengeCreature = function(_, _, duration)
		env.challenged[#env.challenged + 1] = duration
	end
	assert(loadfile("data/libs/functions/combat.lua", "t", env))()
	assert(loadfile(path, "t", env))()
	return env, combat, spell
end

local function near(actual, expected, label)
	assert(math.abs(actual - expected) < 1e-6, ("%s: expected %s, got %s"):format(label, expected, actual))
end

local player = {
	calculateFlatDamageHealing = function()
		return FLAT
	end,
	getEffectiveSkillLevel = function()
		return 100
	end,
	getWheelSpellAdditionalTarget = function()
		return 0
	end,
	getWheelSpellAdditionalDuration = function()
		return 0
	end,
}
function player:getPlayer()
	return self
end

-- Knight attack spells: average = base power * (skill / 100) * (attack / 10) + flat level damage, spread of 10%.
for _, case in ipairs({
	{ "annihilation", 125 },
	{ "berserk", 44 },
	{ "fierce_berserk", 92 },
	{ "groundshaker", 32 },
	{ "whirlwind_throw", 32 },
	{ "brutal_strike", 39 },
	{ "executioners_throw", 60 },
}) do
	local env = loadScript("data/scripts/spells/attack/" .. case[1] .. ".lua")
	local min, max = env.onGetFormulaValues(player, 100, 50, 1)
	local average = case[2] * 1 * 5 + FLAT
	near(min, -average * 0.9, case[1] .. " min")
	near(max, -average * 1.1, case[1] .. " max")
end

-- Knight healing: base power, magic level and shielding (100 shielding counts as 10 magic levels).
for _, case in ipairs({
	{ "bruise_bane", 15 },
	{ "wound_cleansing", 70 },
	{ "fair_wound_cleansing", 225 },
	{ "intense_wound_cleansing", 500 },
}) do
	local env = loadScript("data/scripts/spells/healing/" .. case[1] .. ".lua")
	local min, max = env.onGetFormulaValues(player, 9999, 10)
	local average = case[2] * 0.23 * (10 + 100 / 10) + FLAT
	near(min, average * 0.9, case[1] .. " min")
	near(max, average * 1.1, case[1] .. " max")
end

-- The flat part comes from the player and not from the level argument, so it follows the reduced gain above level 500.
do
	local env = loadScript("data/scripts/spells/attack/ice_strike.lua")
	local min, max = env.onGetFormulaValues(player, 5000, 20)
	near(min, -(FLAT + 20 * 1.403 + 8), "ice strike min")
	near(max, -(FLAT + 20 * 2.203 + 13), "ice strike max")

	env = loadScript("data/scripts/spells/healing/ultimate_healing.lua")
	min, max = env.onGetFormulaValues(player, 5000, 20)
	near(min, FLAT + 20 * 6.8 + 42, "ultimate healing min")
	near(max, FLAT + 20 * 12.9 + 90, "ultimate healing max")

	env = loadScript("data/scripts/runes/avalanche.lua")
	min, max = env.onGetFormulaValues(player, 5000, 20)
	near(min, -(FLAT + 20 * 1.2 + 7), "avalanche min")
	near(max, -(FLAT + 20 * 2.8 + 17), "avalanche max")

	env = loadScript("data/scripts/spells/healing/magic_patch.lua")
	min, max = env.onGetFormulaValues(player, 5000, 20)
	near(max, 20 * 0.2468 + 15, "magic patch max")

	-- Light Stone Shower stops growing at level 20 and magic level 20, so it keeps the capped level.
	env = loadScript("data/scripts/runes/light_stone_shower.lua")
	min, max = env.onGetFormulaValues(player, 5000, 90)
	near(min, -(20 / 5 + 20 * 0.3 + 2), "light stone shower min")
	near(max, -(20 / 5 + 20 * 0.45 + 3), "light stone shower max")
end

-- Sorcerer crippling stances: the incantation words were swapped by the July 2026 patch.
assert(select(3, loadScript("data/scripts/spells/support/expose_weakness.lua")).properties.words[1] == "exori moe tempo")
assert(select(3, loadScript("data/scripts/spells/support/sap_strength.lua")).properties.words[1] == "exori kor tempo")

-- Chivalrous Challenge chains up to four creatures (the caster is the first link, so the value is one lower) and the
-- challenge itself lasts six seconds while the creatures stay melee fighters for twelve.
do
	local env = loadScript("data/scripts/spells/support/chivalrous_challenge.lua")
	local targets, range = env.getChainValue(player)
	assert(targets == 3 and range == 7, "chivalrous challenge chain")
	local monster = {
		getMonster = function(self)
			return self
		end,
		changeTargetDistance = function() end,
		isMonster = function()
			return true
		end,
	}
	env.onChain(player, monster)
	assert(env.challenged[1] == 6000, "chivalrous challenge duration")
end

-- Divine Dazzle keeps its three creatures.
do
	local env = loadScript("data/scripts/spells/support/divine_dazzle.lua")
	local targets, range = env.getChainValue(player)
	assert(targets == 2 and range == 7, "divine dazzle chain")
end

print("vocation adjustment spells: ok")
