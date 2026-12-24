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
	function combat:addCondition() end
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
	env.Condition = function()
		return { setParameter = function() end }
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

-- Shield Bash and Shield Slam: base power, shielding and the defense of the shield. The formula is registered as a
-- level and magic level callback, so the equipped weapon and its element take no part in the damage.
for _, case in ipairs({
	{ "shield_bash", 55 },
	{ "shield_slam", 52 },
}) do
	local env, combat = loadScript("data/scripts/spells/attack/" .. case[1] .. ".lua")
	assert(combat.callbacks.CALLBACK_PARAM_LEVELMAGICVALUE == "onGetFormulaValues", case[1] .. " callback")
	assert(combat.callbacks.CALLBACK_PARAM_SKILLVALUE == nil, case[1] .. " must not use the weapon skill callback")
	env.ItemType = function()
		return {
			isShield = function()
				return true
			end,
			getDefense = function()
				return 40
			end,
		}
	end
	local askedSkill
	local knight = setmetatable({
		getSlotItem = function(_, slot)
			return slot == "CONST_SLOT_RIGHT" and { getId = function() end } or nil
		end,
		getEffectiveSkillLevel = function(_, skill)
			askedSkill = skill
			return 110
		end,
	}, { __index = player })
	local min, max = env.onGetFormulaValues(knight, 300, 12)
	local average = case[2] * 1.1 * 4 + FLAT
	assert(askedSkill == "SKILL_SHIELD", case[1] .. " must scale with shielding")
	near(min, -average * 0.9, case[1] .. " min")
	near(max, -average * 1.1, case[1] .. " max")

	knight.getSlotItem = function() end
	min, max = env.onGetFormulaValues(knight, 300, 12)
	assert(min == 0 and max == 0, case[1] .. " without a shield")
end

-- Mass Spirit Mend and Mass Healing hand their name to the heal in the ninth argument, the position the binding reads
-- it from. Without the name the heal is treated like a potion and loses the bonuses tied to the spell.
for _, case in ipairs({
	{ "mass_spirit_mend", "Mass Spirit Mend" },
	{ "mass_healing", "Mass Healing" },
}) do
	local env = loadScript("data/scripts/spells/healing/" .. case[1] .. ".lua")
	local captured
	env.doTargetCombatHealth = function(...)
		captured = { n = select("#", ...), ... }
	end
	local caster = setmetatable({
		getMagicLevel = function()
			return 20
		end,
		getMaster = function() end,
		isMonster = function()
			return false
		end,
	}, { __index = player })
	env.onTargetCreature(caster, caster)
	assert(captured and captured.n == 9, case[1] .. " heal arguments")
	assert(captured[8] == nil and captured[9] == case[2], case[1] .. " spell name position")
end

-- Death Echo costs 155 mana (release state of June 2026). The July patch lowered its base power to 75 and left the
-- mana alone.
do
	local env, _, spell = loadScript("data/scripts/spells/attack/death_echo.lua")
	assert(spell.properties.mana[1] == 155, "death echo mana")
	local min, max = env.onGetFormulaValues(player, 5000, 20)
	local average = FLAT + 75 / 25 * 20 + 75 / 4
	near(min, -average * 0.9, "death echo min")
	near(max, -average * 1.1, "death echo max")
end

-- Wand and rod attacks no longer spend mana. The mana they generate instead is not implemented yet, and until it is
-- no wand or rod may carry a mana value: the weapon code would require that mana before the attack and count it as
-- mana spent.
-- Five spellbooks are typed as shields in the item data, so the 60% defense gain of spellbooks is checked by id
-- (former defense 14, 18, 19, 17 and 20, rounded up like the other spellbooks).
do
	local file = assert(io.open("data/items/items.xml", "r"))
	local items = file:read("*a"):lower()
	file:close()
	local spellbookDefense = { ["11691"] = 23, ["22755"] = 29, ["29426"] = 31, ["29431"] = 28, ["40594"] = 32 }
	local spellbooks = 0
	local position, wands = 1, 0
	while true do
		local first, last, attributes = items:find("<item%s([^>]*)>", position)
		if not first then
			break
		end
		position = last + 1
		if attributes:sub(-1) ~= "/" then
			local id = attributes:match('id="(%d+)"') or "?"
			local closing = assert(items:find("</item>", position, true), "item " .. id .. " is not closed")
			local body = items:sub(position, closing)
			if body:find('key="weapontype"%s+value="wand"') then
				wands = wands + 1
				assert(not body:find('key="mana"%s+value='), "wand or rod " .. id .. " still has a mana value")
			end
			if spellbookDefense[id] then
				spellbooks = spellbooks + 1
				assert(body:find('key="defense"%s+value="' .. spellbookDefense[id] .. '"'), "spellbook " .. id .. " defense")
			end
			position = closing
		end
	end
	assert(wands >= 70, "wands and rods found: " .. wands)
	assert(spellbooks == 5, "spellbooks found: " .. spellbooks)
end

print("vocation adjustment spells: ok")
