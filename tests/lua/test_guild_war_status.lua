-- Tests of the event that ends the guild wars by date and refreshes the online players.
-- Run from the repository root: luajit tests/lua/test_guild_war_status.lua

local calls = {}
local event

function GlobalEvent(name)
	assert(name == "UpdateGuildWarStatus", "event name")
	event = {
		interval = function(self, milliseconds)
			self.milliseconds = milliseconds
		end,
		register = function(self)
			self.registered = true
		end,
	}
	return event
end

local queryResult = true
db = {
	query = function(sql)
		calls[#calls + 1] = sql
		return queryResult
	end,
}

local refreshResult = true
Game = {
	refreshGuildWars = function()
		calls[#calls + 1] = "refresh"
		return refreshResult
	end,
}

assert(loadfile("data/scripts/globalevents/update_guild_war_status.lua"))()
assert(event.registered, "the event is registered")
assert(event.milliseconds == 60000, "the event runs each minute")
assert(#calls == 0, "nothing runs before the event")

-- A failed query is not a failure of the event: false would log an error of the script.
for _, result in ipairs({ true, false }) do
	calls, queryResult, refreshResult = {}, result, result
	assert(event.onThink(60000) == true, "the event keeps running")
	assert(#calls == 2, "one update and one refresh")
	assert(calls[1]:find("^UPDATE `guild_wars` SET `status` = 4"), "the wars end first")
	assert(calls[2] == "refresh", "the players are refreshed after the update")
end

print("Guild war status: passed")
