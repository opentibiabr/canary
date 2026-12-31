-- Run from the repository root: lua tests/lua/test_store_coin_transfer.lua
-- A transfer of coins gives them only when the sender paid, and returns them when the other account cannot receive.
GameStore = {
	StoreErrors = { STORE_ERROR_TRANSFER = 1 },
	HistoryTypes = { HISTORY_TYPE_NONE = 0 },
	CoinType = { Transferable = 1 },
}
local events
package.loaded["gamestore.helpers"] = {}
package.loaded["gamestore.bundles"] = {}
package.loaded["gamestore.senders"] = setmetatable({ sendStoreError = "error", sendStorePurchaseSuccessful = "success" }, {
	__index = function()
		return function() end
	end,
})
package.path = "data/libs/?.lua;" .. package.path
local parsers = require("gamestore.parsers")

function addPlayerEvent(event)
	events[event] = (events[event] or 0) + 1
end
function GameStore.insertHistory()
	events.history = (events.history or 0) + 1
end

local canPay, canReceive, canReturn, sender, receiver
db = {
	escapeString = function(text)
		return "'" .. text .. "'"
	end,
	storeQuery = function()
		return 1
	end,
	query = function(query)
		if canReceive then
			receiver = receiver + tonumber(query:match("%+ (%d+) WHERE"))
		end
		return canReceive
	end,
}
Result = {
	getNumber = function()
		return 2
	end,
}
local player = {
	getName = function()
		return "Sender"
	end,
	getAccountId = function()
		return 1
	end,
	getTransferableCoins = function()
		return 100
	end,
	removeTransferableCoinsBalance = function(_, amount)
		if canPay then
			sender = sender - amount
		end
		return canPay
	end,
	addTransferableCoinsBalance = function(_, amount)
		if canReturn then
			sender = sender + amount
		end
		return canReturn
	end,
	updateUIExhausted = function() end,
}
function Player()
	return player
end
local message = {
	getString = function()
		return "Receiver"
	end,
	getU32 = function()
		return 25
	end,
}

local function transfer(pays, receives, returns)
	events, canPay, canReceive, sender, receiver = {}, pays, receives, 100, 0
	canReturn = returns ~= false
	parsers.parseTransferableCoins(1, message)
end

transfer(true, true)
assert(sender == 75 and receiver == 25 and events.success == 1 and events.history == 2 and not events.error)

-- The website spent the coins after the check of the balance.
transfer(false, true)
assert(sender == 100 and receiver == 0 and events.error == 1 and not events.success and not events.history)

transfer(true, false)
assert(sender == 100 and receiver == 0 and events.error == 1 and not events.success and not events.history)
-- Nothing works after the payment: the player and the log hear about the lost coins.
local logged = 0
logger = {
	error = function()
		logged = logged + 1
	end,
}
transfer(true, false, false)
assert(sender == 75 and receiver == 0 and events.error == 1 and logged == 1 and not events.success)
print("store coin transfer regressions passed")
