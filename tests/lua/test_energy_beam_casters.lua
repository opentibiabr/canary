-- Run: luajit tests/lua/test_energy_beam_casters.lua
-- Monsters cast Energy Beam by name, so its script must execute for a caster that is not a player.
local passed, failed = 0, 0
local executed, spell

local function test(name, callback)
	local ok, err = pcall(callback)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		print("FAIL: " .. name .. ": " .. err)
	end
end

local function chain(object)
	return setmetatable(object, {
		__index = function()
			return function(self)
				return self
			end
		end,
	})
end

local combats = 0
Combat = function()
	combats = combats + 1
	local id = combats
	return chain({
		execute = function()
			executed = id
			return true
		end,
	})
end
createCombatArea = function() end
Spell = function()
	spell = chain({})
	return spell
end

local function caster(wod)
	return {
		getPlayer = function()
			if wod == nil then
				return nil
			end
			return {
				instantSkillWOD = function()
					return wod
				end,
			}
		end,
	}
end

dofile("data/scripts/spells/attack/energy_beam.lua")
local onCastSpell = spell.onCastSpell
local cases = {
	{ "a monster", caster(nil), 1 },
	{ "a player", caster(false), 1 },
	{ "a player with Beam Mastery", caster(true), 2 },
}
for _, case in ipairs(cases) do
	test("energy_beam executes for " .. case[1], function()
		executed = nil
		assert(onCastSpell(case[2], {}) == true, "the cast returned false")
		assert(executed == case[3], "expected combat " .. case[3] .. ", got " .. tostring(executed))
	end)
end

print(string.format("%d passed, %d failed", passed, failed))
os.exit(failed == 0 and 0 or 1)
