-- Run: luajit tests/lua/test_hireling_reload.lua
-- A core reload keeps the hirelings in memory, and /reload only goes on once all of them are saved.
local passed, failed = 0, 0
local function check(name, condition)
	if condition then
		passed = passed + 1
	else
		failed = failed + 1
		print("FAIL: " .. name)
	end
end

local noop = function() end
Player = {}
logger = { info = noop, warn = noop, debug = noop, error = noop }
dofile("data/libs/systems/hireling.lua")

local kept = Hireling:new({ id = 7, player_id = 3, cid = 42 })
table.insert(HIRELINGS, kept)
PLAYER_HIRELINGS[3] = { kept }
HIRELING_OUTFIT_CHANGING[3] = 7
Hireling.getName = nil
dofile("data/libs/systems/hireling.lua")
check("a core reload keeps the hirelings", getHirelingById(7) == kept and #HIRELINGS == 1)
check("a core reload keeps the hirelings of each player", PLAYER_HIRELINGS[3] and PLAYER_HIRELINGS[3][1] == kept)
check("a core reload keeps the creature of the hireling", kept.cid == 42)
check("a core reload keeps an open outfit window", HIRELING_OUTFIT_CHANGING[3] == 7)
check("the hirelings get the reloaded functions", kept.getName ~= nil and kept:getName() == "hireling")

local function hireling(isSaved)
	return {
		save = function()
			return isSaved
		end,
		getName = function()
			return "Hireling"
		end,
		getId = function()
			return 1
		end,
	}
end

HIRELINGS = {}
check("no hirelings is a success", SaveHirelings() == true)
HIRELINGS = { hireling(true), hireling(true) }
check("all saved is a success", SaveHirelings() == true)
HIRELINGS = { hireling(false), hireling(true) }
check("one failed write is a failure", SaveHirelings() == false)

local talkAction
TalkAction = function()
	talkAction = { separator = noop, groupType = noop, register = noop }
	return talkAction
end
RELOAD_TYPE_CORE = 1
MESSAGE_EVENT_ADVANCE = 1
MESSAGE_ADMINISTRATOR = 2
configKeys = { ALLOW_RELOAD = 1 }
configManager = {
	getBoolean = function()
		return true
	end,
}
logCommand = noop
saveServer = noop
local reloads = 0
Game = {
	reload = function()
		reloads = reloads + 1
	end,
}
local message
local player = {
	sendTextMessage = function(_, _, text)
		message = text
	end,
}
dofile("data/scripts/talkactions/god/reload.lua")

talkAction.onSay(player, "/reload", "core")
check("a failed write cancels the reload", reloads == 0)
check("the player is told about it", message:find("Reload cancelled", 1, true) ~= nil)
HIRELINGS = { hireling(true) }
talkAction.onSay(player, "/reload", "core")
check("the reload goes on once the hirelings are saved", reloads == 1)

print(string.format("%d passed, %d failed", passed, failed))
os.exit(failed == 0 and 0 or 1)
