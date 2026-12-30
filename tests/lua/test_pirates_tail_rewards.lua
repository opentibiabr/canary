-- Run: lua tests/lua/test_pirates_tail_rewards.lua [source-root]
-- Loads every creature script of the quest, as the server does: a repeated event name is not registered.
local sourceRoot = arg[1] or "."
local questRoot = sourceRoot .. "/data-otservbr-global/scripts/quests/a_pirates_tail/"
local events = {}

CreatureEvent = function(name)
	return {
		register = function(self)
			assert(not events[name], "event registered twice: " .. name)
			events[name] = self
		end,
	}
end

local storage, achievements, mounts = {}, {}, {}
local killed = 47513
Storage = { Quest = { U12_60 = { APiratesTail = { TentuglyKilled = killed, RatmiralKilled = 47515 } } } }
local player = {
	getStorageValue = function(_, key)
		return storage[key] or -1
	end,
	setStorageValue = function(_, key, value)
		storage[key] = value
	end,
	addAchievement = function(_, name)
		achievements[name] = true
	end,
	addMount = function(_, id)
		mounts[id] = true
	end,
}
Player = function(id)
	return id == 1 and player or nil
end

for _, file in ipairs({ "creaturescripts_a_pirates_tail_bosses.lua", "creaturescripts_ratmiral_death.lua", "creaturescripts_tentugly_death.lua" }) do
	local handle = io.open(questRoot .. file, "r")
	if handle then
		handle:close()
		dofile(questRoot .. file)
	end
end

local monster = {
	getDamageMap = function()
		return { [1] = { total = 10 } }
	end,
}
assert(events.TentuglysHeadDeath, "TentuglysHeadDeath is not registered")
events.TentuglysHeadDeath.onDeath({
	getMonster = function()
		return monster
	end,
})

assert(storage[killed] == 1, "the kill was not stored")
assert(achievements["Release the Kraken"], "the achievement was not given")
assert(mounts[175], "the mount was not given")
print("test_pirates_tail_rewards: passed")
