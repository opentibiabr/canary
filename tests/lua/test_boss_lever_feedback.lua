-- Run from the repository root: luajit tests/lua/test_boss_lever_feedback.lua
local function noop() end
local action = { aid = noop, register = noop }
local death = { register = noop }
local zone = { addArea = noop, blockFamiliars = noop, setRemoveDestination = noop }
local message
function zone:sendTextMessage(_, text)
	message = text
end
function Action()
	return action
end
function CreatureEvent()
	return death
end
function Zone()
	return zone
end
toKey = string.lower
addEvent = noop
onDeathForDamagingPlayers = noop

dofile("data/libs/functions/boss_lever.lua")
dofile("data/scripts/creaturescripts/monster/boss_lever_death.lua")

local boss = BossLever({
	boss = { name = "The Pale Worm" },
	timeToFightAgain = 3600,
	timeToDefeat = 300,
	playerPositions = {},
	specPos = {},
	exit = {},
})
assert(boss:aid(1):register())

-- Exercise the wrapper installed on Action, including an explicit refusal.
local player = {}
for _, result in ipairs({ true, false }) do
	function boss:onUse(user)
		assert(self == boss and user == player)
		return result
	end
	assert(action.onUse(player) == result, "BossLever dropped the " .. tostring(result) .. " result")
end

local function checkDeath(name, subject)
	BossLever[name:lower()] = boss
	message = nil
	death.onDeath({
		getName = function()
			return name
		end,
	})
	assert(message == subject .. " has been defeated. You have 60 seconds to leave the room.", tostring(message))
end

checkDeath("The Pale Worm", "The Pale Worm")
checkDeath("the Pale Worm", "the Pale Worm")
checkDeath("Faceless Bane", "The Faceless Bane")
checkDeath("Theatre Beast", "The Theatre Beast")
