-- Loaded from extensions/ext-example/data/scripts after the datapack scripts, and
-- again by /reload scripts. ExtExample is registered from C++ (onLuaInit).
local extExample = TalkAction("!extexample")

function extExample.onSay(player, words, param)
	local stats = ExtExample.getStats()
	player:sendTextMessage(MESSAGE_ATTENTION, ("%s | logins=%d experience=%d"):format(stats.greeting, stats.logins, stats.experience))
	return true
end

extExample:groupType("normal")
extExample:register()
