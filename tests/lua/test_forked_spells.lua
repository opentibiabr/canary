-- Actual Lua spell callbacks plus static checks of their C++ chain contract.
-- Run from the repository root: lua tests/lua/test_forked_spells.lua
local function loadSpell(path)
	local env, combat, spell = {}, { callbacks = {}, parameters = {} }, { properties = {} }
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
	env.Combat = function()
		return combat
	end
	env.Spell = function()
		return spell
	end
	assert(loadfile("data/scripts/spells/" .. path .. ".lua", "t", env))()
	return env, combat, spell
end

-- LuaJIT, which the CI uses, has no table.pack.
local function packResults(...)
	return { n = select("#", ...), ... }
end

local bonus = 0
local caster = {
	getWheelSpellAdditionalTarget = function()
		return bonus
	end,
	calculateFlatDamageHealing = function()
		return 25
	end,
}
function caster:getPlayer()
	return self
end

for _, config in ipairs({
	{ file = "attack/forked_glacier", id = 317, count = 7, power = 90, element = "ICE" },
	{ file = "attack/forked_thorns", id = 318, count = 6, power = 97, element = "EARTH" },
}) do
	local env, combat, spell = loadSpell(config.file)
	assert(spell.properties.id[1] == config.id)
	assert(spell.properties.range[1] == 7 and spell.properties.cooldown[1] == 6000)
	assert(combat.parameters.COMBAT_PARAM_TYPE == "COMBAT_" .. config.element .. "DAMAGE")
	for _, extra in ipairs({ 0, 1, 2 }) do
		bonus = extra
		local count, distance, backtracking, fanOut, initialRange =
			env[combat.callbacks.CALLBACK_PARAM_CHAINVALUE](caster)
		assert(count == config.count + extra and distance == 4)
		assert(backtracking == false and fanOut == true and initialRange == 7)
	end
	local low, high = env[combat.callbacks.CALLBACK_PARAM_LEVELMAGICVALUE](caster, 100, 100)
	local mean = 25 + config.power * 4 + config.power / 4
	assert(math.abs(low + mean * 0.9) < 0.0001 and math.abs(high + mean * 1.1) < 0.0001)
end

-- Existing three-result callbacks keep the same Lua output contract.
local penanceEnv, penanceCombat = loadSpell("attack/chained_penance")
local penanceValues = packResults(penanceEnv[penanceCombat.callbacks.CALLBACK_PARAM_CHAINVALUE](caster))
assert(penanceValues.n == 6 and penanceValues[6] == 5, "preserve per-bounce damage reduction")

bonus = 0
for _, config in ipairs({ { "support/chivalrous_challenge", 6 }, { "support/divine_dazzle", 2 } }) do
	local env, combat = loadSpell(config[1])
	local values = packResults(env[combat.callbacks.CALLBACK_PARAM_CHAINVALUE](caster))
	assert(values.n == 3 and values[1] == config[2] and values[2] == 7 and values[3] == false)
end

local file = assert(io.open("src/creatures/combat/combat.cpp", "r"))
local source = file:read("*a")
file:close()
local function contains(text)
	assert(source:find(text, 1, true), "Missing chain contract: " .. text)
end
contains("lua_pcall(L, 1, 6 /*nReturnValues*/, 0)")
contains("maxTargets = LuaScriptInterface::getNumber<uint8_t>(L, -6)")
contains("fanOut = LuaScriptInterface::getBoolean(L, -3)")
contains("initialRange = LuaScriptInterface::getNumber<uint8_t>(L, -2)")
contains("damageReduction = LuaScriptInterface::getNumber<uint8_t>(L, -1)")
contains("lua_pop(L, 6)")
contains("[weakCombat, weakCaster, weakTarget, from, affected, damageMultiplier, elementalSpellCast]")
contains("weakCombat.lock()")
contains("weakCaster.lock()")
contains("weakTarget.lock()")
contains("!caster->isRemoved() && !caster->isDead() && !nextTarget->isRemoved() && !nextTarget->isDead()")
contains("std::min<uint64_t>(chainIndex * chainDelay, std::numeric_limits<uint32_t>::max())")
contains("combat->doCombat(caster, nextTarget, from, affected, damageMultiplier, elementalSpellCast)")
local callback = assert(source:match("bool ChainCallback::onChainCombat(.-)bool ChainPickerCallback::onChainCombat"))
assert(callback:find("resetScriptEnv%(%)%s*;%s*return false;%s*}%s*maxTargets ="))
contains(
	"if (!params.chainCallback->getChainValues(caster, maxTargets, chainDistance, backtracking, fanOut, initialRange, damageReduction))"
)
local picker = assert(source:match("bool ChainPickerCallback::onChainCombat(.-)//%*"))
assert(not picker:find("return true;", 1, true))
assert(picker:find("resetScriptEnv%(%)%s*;%s*return false;%s*}%s*const bool result"))
local file = assert(io.open("src/creatures/combat/combat.hpp", "r"))
local header = file:read("*a")
file:close()
assert(header:find("class Combat : public std::enable_shared_from_this<Combat>", 1, true))
print("PASS: actual forked and legacy Lua callbacks; static six-result, lifetime and error-path contracts")
