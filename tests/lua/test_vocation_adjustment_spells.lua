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
	function combat:addCondition(condition)
		self.conditions = self.conditions or {}
		self.conditions[#self.conditions + 1] = condition
	end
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
	env.Condition = function(conditionType)
		local condition = { type = conditionType, parameters = {} }
		function condition:setParameter(key, value)
			self.parameters[key] = value
		end
		return condition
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
-- level and magic level callback, so the element attack of the equipped weapon does not split the damage. Mana,
-- cooldown, level and the ten seconds of the debuff are the values of the June 2026 vocation adjustments.
for _, case in ipairs({
	{ "shield_bash", 55, mana = 30, cooldown = 4000, level = 18 },
	{ "shield_slam", 52, mana = 110, cooldown = 6000, level = 30 },
}) do
	local env, combat, spell = loadScript("data/scripts/spells/attack/" .. case[1] .. ".lua")
	assert(combat.callbacks.CALLBACK_PARAM_LEVELMAGICVALUE == "onGetFormulaValues", case[1] .. " callback")
	assert(combat.callbacks.CALLBACK_PARAM_SKILLVALUE == nil, case[1] .. " must not use the weapon skill callback")
	assert(combat.parameters.COMBAT_PARAM_TYPE == "COMBAT_PHYSICALDAMAGE" and combat.parameters.COMBAT_PARAM_BLOCKARMOR == 1, case[1] .. " is physical and reduced by armor")
	local debuff = combat.conditions and combat.conditions[1]
	assert(debuff and #combat.conditions == 1 and debuff.type == "CONDITION_ATTRIBUTES", case[1] .. " debuff")
	assert(debuff.parameters.CONDITION_PARAM_SUBID == "AttrSubId_ShieldAttackDebuff" and debuff.parameters.CONDITION_PARAM_TICKS == 10000, case[1] .. " debuff id and duration")
	assert(spell.properties.mana[1] == case.mana and spell.properties.cooldown[1] == case.cooldown and spell.properties.level[1] == case.level, case[1] .. " mana, cooldown and level")

	local isShield = true
	env.ItemType = function()
		return {
			isShield = function()
				return isShield
			end,
			getDefense = function()
				return 40
			end,
		}
	end
	local askedSkill
	local knight = setmetatable({
		getEffectiveSkillLevel = function(_, skill)
			askedSkill = skill
			return 110
		end,
	}, { __index = player })
	local average = case[2] * 1.1 * 4 + FLAT
	-- The shield counts in either hand, and only the two hand slots may be asked for.
	for _, hand in ipairs({ "CONST_SLOT_LEFT", "CONST_SLOT_RIGHT" }) do
		knight.getSlotItem = function(_, slot)
			assert(slot == "CONST_SLOT_LEFT" or slot == "CONST_SLOT_RIGHT", case[1] .. " asked for an unknown slot: " .. tostring(slot))
			return slot == hand and { getId = function() end } or nil
		end
		local min, max = env.onGetFormulaValues(knight, 300, 12)
		assert(askedSkill == "SKILL_SHIELD", case[1] .. " must scale with shielding")
		near(min, -average * 0.9, case[1] .. " min, shield in " .. hand)
		near(max, -average * 1.1, case[1] .. " max, shield in " .. hand)
	end

	-- An item in the hand that is not a shield does not count.
	isShield = false
	local min, max = env.onGetFormulaValues(knight, 300, 12)
	assert(min == 0 and max == 0, case[1] .. " with a weapon in both hands")

	knight.getSlotItem = function() end
	knight.sendCancelMessage = function() end
	knight.getPosition = function()
		return { sendMagicEffect = function() end }
	end
	min, max = env.onGetFormulaValues(knight, 300, 12)
	assert(min == 0 and max == 0, case[1] .. " without a shield")
	assert(spell.onCastSpell(knight, {}) == false, case[1] .. " cannot be cast without a shield")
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
	assert(captured[3] == "COMBAT_HEALING" and captured[7] == "ORIGIN_SPELL", case[1] .. " heal type and origin")
end

-- The two cases above only hold while the binding keeps reading the name from the ninth argument.
do
	local file = assert(io.open("src/lua/functions/core/game/global_functions.cpp", "r"))
	local source = file:read("*a")
	file:close()
	local body = assert(source:match("int GlobalFunctions::luaDoTargetCombatHealth%(lua_State%* L%) {(.-)\r?\n}"), "doTargetCombatHealth binding")
	assert(body:find("damage.instantSpellName = Lua::getString(L, 9);", 1, true), "the binding reads the spell name from the ninth argument")
end

-- Death Echo costs 155 mana (release state of June 2026). The July patch lowered its base power to 75 and left the
-- mana alone.
do
	local env, _, spell = loadScript("data/scripts/spells/attack/death_echo.lua")
	assert(spell.properties.mana[1] == 155, "death echo mana")
	assert(spell.properties.cooldown[1] == 6000 and spell.properties.level[1] == 120, "death echo cooldown and level")
	local echoMin, echoMax = env.onGetEchoFormulaValues(player, 5000, 20)
	local min, max = env.onGetFormulaValues(player, 5000, 20)
	local average = FLAT + 75 / 25 * 20 + 75 / 4
	near(min, -average * 0.9, "death echo min")
	near(max, -average * 1.1, "death echo max")
	near(echoMin, -average * 0.9 * 0.5, "death echo second hit min")
	near(echoMax, -average * 1.1 * 0.5, "death echo second hit max")
end

-- Wand and rod attacks no longer spend mana. The mana they generate instead is not implemented yet, and until it is
-- no wand or rod may carry a mana value: the weapon code would require that mana before the attack and count it as
-- mana spent.
-- Seven spellbooks were typed as shields in the item data, so their type and defense are checked by id. The first five
-- have the 60% defense gain of spellbooks (former defense 14, 18, 19, 17 and 20, rounded up like the other spellbooks).
do
	local file = assert(io.open("data/items/items.xml", "r"))
	local items = file:read("*a"):lower():gsub("<!%-%-.-%-%->", "")
	file:close()
	-- Every value an item gives to a key, whatever the order, quoting or spacing of the attribute.
	local function valuesByKey(body)
		local values = {}
		for tag in body:gmatch("<attribute%s[^>]*>") do
			local key = tag:match("%skey%s*=%s*[\"']([^\"']*)[\"']")
			if key then
				values[key] = values[key] or {}
				values[key][tag:match("%svalue%s*=%s*[\"']([^\"']*)[\"']") or ""] = true
			end
		end
		return values
	end
	local spellbookDefense = { ["11691"] = 23, ["22755"] = 29, ["29426"] = 31, ["29431"] = 28, ["40594"] = 32, ["52355"] = 34, ["52356"] = 34 }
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
			local values = valuesByKey(items:sub(position, closing))
			if values.weapontype and values.weapontype.wand then
				wands = wands + 1
				assert(not values.mana, "wand or rod " .. id .. " still has a mana value")
			end
			if spellbookDefense[id] then
				spellbooks = spellbooks + 1
				assert(values.weapontype and values.weapontype.spellbook, "spellbook " .. id .. " type")
				assert(values.defense and values.defense[tostring(spellbookDefense[id])], "spellbook " .. id .. " defense")
			end
			position = closing
		end
	end
	assert(wands >= 70, "wands and rods found: " .. wands)
	assert(spellbooks == 7, "spellbooks found: " .. spellbooks)
end

-- The probes named after 15.30 run on the client versions 15.30 to 15.32 and on no other.
do
	local talkAction = setmetatable({}, {
		__index = function()
			return function() end
		end,
	})
	local sent
	local env = setmetatable({
		TalkAction = function()
			return talkAction
		end,
		NetworkMessage = function()
			return setmetatable({
				sendToPlayer = function()
					sent = true
				end,
			}, {
				__index = function()
					return function() end
				end,
			})
		end,
		logCommand = function() end,
		logger = { info = function() end },
	}, {
		__index = function(_, key)
			return _G[key] or key
		end,
	})
	assert(loadfile("data/scripts/talkactions/god/protocol_probe.lua", "t", env))()
	for version, accepted in pairs({ [1100] = false, [1529] = false, [1530] = true, [1532] = true, [1533] = false }) do
		local refused
		sent = false
		talkAction.onSay({
			getClient = function()
				return { version = version }
			end,
			getName = function()
				return "tester"
			end,
			sendCancelMessage = function(_, text)
				refused = text
			end,
			sendTextMessage = function() end,
		}, "/protocol1530", "stance-clear")
		assert(sent == accepted and (refused ~= nil) == not accepted, "15.30 probe on protocol " .. version)
	end
end

print("vocation adjustment spells: ok")
