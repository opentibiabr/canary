-- Run from the repository root: lua tests/lua/test_premium_days_failure.lua
-- When the account cannot be saved, nobody pays for the premium days and nobody is told that they changed.
package.path = "data/libs/?.lua;" .. package.path
GameStore = require("gamestore.constants")
package.loaded["gamestore.senders"] = {}
local purchases = require("gamestore.purchases")

configManager = {
	getBoolean = function()
		return true
	end,
}
configKeys = {}
MESSAGE_EVENT_ADVANCE, MESSAGE_STATUS, MESSAGE_LOOK = 1, 2, 3
RETURNVALUE_NOTPOSSIBLE, CONST_ME_TELEPORT, CONST_ME_HOLYAREA, CONST_ME_MAGIC_RED = 1, 2, 3, 4
function logCommand() end
function string:trim()
	return (self:gsub("^%s+", ""):gsub("%s+$", ""))
end
function string:split(separator)
	local parts = {}
	for part in self:gmatch("[^" .. separator .. "]+") do
		parts[#parts + 1] = part
	end
	return parts
end

-- The website sold 30 days after the login, so the server still has 10 in memory.
local saves, events, memoryDays, storedDays
local player = {
	getName = function()
		return "Target"
	end,
	getPosition = function()
		return { sendMagicEffect = function() end }
	end,
	getPremiumDays = function()
		return 10
	end,
	getVipDays = function()
		return memoryDays
	end,
	addPremiumDays = function()
		return saves
	end,
	removePremiumDays = function(_, days)
		if saves then
			memoryDays = math.max(0, storedDays - days)
		end
		return saves
	end,
}
for _, name in ipairs({ "onAddVip", "onRemoveVip", "sendTextMessage", "sendCancelMessage" }) do
	player[name] = function()
		events[name] = (events[name] or 0) + 1
	end
end
function Player()
	return player
end

local registered
local function newScript()
	registered = { id = function() end, separator = function() end, groupType = function() end, register = function() end }
	return registered
end
Action, TalkAction = newScript, newScript

local function run(result, callback)
	saves, events, memoryDays, storedDays = result, {}, 10, 40
	return pcall(callback)
end

-- The store: the error stops the purchase before the payment.
local ok, reason = run(false, function()
	purchases.processPremiumPurchase(player, 3030)
end)
assert(not ok and reason.code == 0 and reason.message, "a failed purchase must stop with a message")
assert(not events.onAddVip, "a failed purchase must not start the VIP")
assert(run(true, function()
	purchases.processPremiumPurchase(player, 3030)
end) and events.onAddVip == 1)

-- The scroll stays in the backpack.
dofile("data/scripts/actions/items/premium_scroll.lua")
local scroll = registered
local removed = 0
local item = {
	remove = function()
		removed = removed + 1
	end,
}
assert(run(false, function()
	scroll.onUse(player, item)
end))
assert(removed == 0 and events.sendCancelMessage == 1 and not events.sendTextMessage)
assert(run(true, function()
	scroll.onUse(player, item)
end))
assert(removed == 1 and events.sendTextMessage == 1)

-- The command of the staff.
dofile("data/scripts/talkactions/god/manage_vip.lua")
local vip = registered
for param, vipEvent in pairs({ ["adddays, Target, 5"] = "onAddVip", ["removedays, Target, 5"] = false, ["removedays, Target, 15"] = false, ["removedays, Target, 50"] = "onRemoveVip", ["remove, Target"] = "onRemoveVip" }) do
	assert(run(false, function()
		vip.onSay(player, "/vip", param)
	end))
	assert(events.sendCancelMessage == 1 and not events.sendTextMessage and not events.onAddVip and not events.onRemoveVip, param)
	assert(run(true, function()
		vip.onSay(player, "/vip", param)
	end))
	assert(events.sendTextMessage == 1 and not events.sendCancelMessage, param)
	assert(events.onAddVip == (vipEvent == "onAddVip" and 1 or nil) and events.onRemoveVip == (vipEvent == "onRemoveVip" and 1 or nil), param)
	assert(vipEvent ~= "onRemoveVip" or memoryDays == 0, param)
end
-- What is not at least one whole day changes nothing.
for _, param in ipairs({ "adddays, Target, 0.5", "removedays, Target, 0.5", "removedays, Target, -1", "removedays, Target, x", "removedays, Target" }) do
	assert(run(true, function()
		vip.onSay(player, "/vip", param)
	end))
	assert(memoryDays == 10 and not events.onAddVip and not events.onRemoveVip, param)
	assert((events.sendTextMessage or 0) + (events.sendCancelMessage or 0) == 1, param)
end
print("premium days failure regressions passed")
