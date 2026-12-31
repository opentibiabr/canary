local get = TalkAction("/getkv")

function get.onSay(player, words, param)
	local key, playerName = string.splitFirst(param, ",")
	if not playerName then
		playerName = player:getName()
	end

	local targetPlayer = Player(playerName)
	if not targetPlayer then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Player " .. playerName .. " not found.")
		return true
	end

	local value = targetPlayer:kv():get(key)
	if value then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "kv[" .. key .. "] for " .. playerName .. ": " .. PrettyString(value))
	else
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Key " .. key .. " not found for " .. playerName .. ".")
	end
	return true
end

get:separator(" ")
get:groupType("god")
get:register()

local getAllKV = TalkAction("/getallkv")

function getAllKV.onSay(player, words, param)
	local playerName = param
	if not playerName or playerName == "" then
		playerName = player:getName()
	end

	local targetPlayer = Player(playerName)
	if not targetPlayer then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Player " .. playerName .. " not found.")
		return true
	end

	local kv = targetPlayer:kv()
	if not kv then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Error: target player does not have a KV instance.")
		return true
	end

	local found = false
	local keys = kv:keys()
	if not keys then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "No keys found.")
		return true
	end

	table.sort(keys, function(a, b)
		return tostring(a):lower() < tostring(b):lower()
	end)

	for _, key in ipairs(keys) do
		local value = kv:get(key)
		if type(value) == "number" and value >= 0 then
			player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "kv[" .. key .. "] = " .. PrettyString(value))
			found = true
		end
	end

	if not found then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "No KV found with value >= 0 for " .. playerName .. ".")
	end
	return true
end

getAllKV:separator(" ")
getAllKV:groupType("god")
getAllKV:register()

local set = TalkAction("/setkv")

function set.onSay(player, words, param)
	local key, rest = string.splitFirst(param, ",")
	if not key or not rest then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Usage: /setkv <key>,<value>[,<playerName>]")
		return true
	end

	local value, playerName = string.splitFirst(rest, ",")
	local targetPlayer = player
	if playerName then
		local creature = Creature(playerName)
		if creature and creature:isPlayer() then
			targetPlayer = creature:getPlayer()
		else
			player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Player '" .. playerName .. "' not found or is not a valid player.")
			return true
		end
	end
	local success, parsedValue = pcall(load("return " .. value))
	if not success then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Invalid value format.")
		return true
	end
	local kv = targetPlayer:kv()
	if not kv then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Error: target player does not have a KV instance.")
		return true
	end
	kv:set(key, parsedValue)
	player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "KV: [" .. key .. "] = " .. PrettyString(parsedValue) .. " set for " .. targetPlayer:getName())
	return true
end

set:separator(" ")
set:groupType("god")
set:register()

local bossCooldown = TalkAction("/clearcooldown")

function bossCooldown.onSay(player, words, param)
	local boss, playerName = string.splitFirst(param, ",")
	if not playerName then
		playerName = player:getName()
	end
	local targetPlayer = Player(playerName)
	if not targetPlayer then
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Player " .. playerName .. " not found.")
		return true
	end
	targetPlayer:setBossCooldown(boss, 0)
	player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Boss cooldown for " .. playerName .. " cleared.")
	targetPlayer:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Boss cooldown for " .. boss .. " cleared.")
	return true
end

bossCooldown:separator(" ")
bossCooldown:groupType("god")
bossCooldown:register()
