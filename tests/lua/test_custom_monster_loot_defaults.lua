-- Run: luajit tests/lua/test_custom_monster_loot_defaults.lua
-- The custom loot system ships disabled: no monster type gets extra loot at startup.
local event
local created = {}

GlobalEvent = function()
	event = { register = function() end }
	return event
end
logger = { debug = function() end, error = function() end }
local function monsterType(name)
	return {
		getName = function()
			return name
		end,
		createLoot = function()
			created[#created + 1] = name
		end,
	}
end
Game = {
	getMonsterTypeByName = monsterType,
	getMonsterTypes = function()
		return { Dragon = monsterType("Dragon"), Rat = monsterType("Rat") }
	end,
}

dofile("data/scripts/systems/custom_monster_loot.lua")
event.onStartup()

if #created > 0 then
	print("FAIL: custom loot added to " .. table.concat(created, ", "))
	print("0 passed, 1 failed")
	os.exit(1)
end
print("1 passed, 0 failed")
