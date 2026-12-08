-- Loaded from modules/mod-example/data/scripts after the datapack scripts, and
-- again by /reload scripts. ModExample is registered from C++ (onLuaInit).
local modExample = TalkAction("!modexample")

function modExample.onSay(player, words, param)
	local stats = ModExample.getStats()
	player:sendTextMessage(MESSAGE_ATTENTION, ("%s | logins=%d experience=%d"):format(stats.greeting, stats.logins, stats.experience))
	return true
end

modExample:groupType("normal")
modExample:register()
