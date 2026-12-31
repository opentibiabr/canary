local vipGod = TalkAction("/vip")

local config = {
	minDays = 1, -- minimum number of days that can be added
	maxDays = 90, -- maximum days that can be added
}

-- The server removes only the days that the account has, also the ones that the website added after the login.
local allDays = 0xFFFF

local function removeDays(player, target, days)
	if target:removePremiumDays(days) then
		return true
	end
	player:sendCancelMessage("The VIP days could not be saved. Nothing changed.")
	return false
end

function vipGod.onSay(player, words, param)
	if not configManager.getBoolean(configKeys.VIP_SYSTEM_ENABLED) then
		player:sendCancelMessage("Vip System are not enabled!")
		return true
	end

	-- create log
	logCommand(player, words, param)

	local params = param:split(",")
	local action = (params[1] or ""):trim():lower()

	local targetName = (params[2] or ""):trim()
	if action == "" or targetName == "" then
		player:sendTextMessage(MESSAGE_LOOK, "Command invalid.\nUsage:\n/vip <action>, <name>, [, <value>]\n\nAvailable actions:\ncheck, adddays, removedays, remove")
		return true
	end

	local target = Player(targetName)
	if not target then
		player:sendTextMessage(MESSAGE_LOOK, string.format('Player "%s" is not online or does not exist!', targetName))
		return true
	end

	local targetVipDays = target:getVipDays()
	targetName = target:getName()

	if action == "check" then
		player:sendTextMessage(MESSAGE_STATUS, string.format('"%s" has %s VIP day(s) left.', targetName, (targetVipDays == 0xFFFF and "infinite" or targetVipDays)))
	elseif action == "adddays" then
		local amount = math.floor(tonumber(params[3]) or 0)
		if amount <= 0 then
			player:sendCancelMessage("<value> has to be a numeric value.")
			return true
		end

		if amount < config.minDays or amount > config.maxDays then
			player:sendTextMessage(MESSAGE_LOOK, string.format("You can only add %d to %d VIP days at a time.", config.minDays, config.maxDays))
			return true
		end

		if not target:addPremiumDays(amount) then
			player:sendCancelMessage("The VIP days could not be saved. Nothing changed.")
			return true
		end
		target:onAddVip(amount)
		target:getPosition():sendMagicEffect(CONST_ME_HOLYAREA)
		player:sendTextMessage(MESSAGE_STATUS, string.format('"%s" received %d VIP day(s) and now has %d VIP day(s)', targetName, amount, target:getVipDays()))
	elseif action == "removedays" then
		local amount = math.floor(tonumber(params[3]) or 0)
		if amount <= 0 then
			player:sendTextMessage(MESSAGE_LOOK, "<value> has to be a numeric value.")
			return true
		end
		if not removeDays(player, target, math.min(amount, allDays)) then
			return true
		end
		if target:getVipDays() == 0 then
			target:onRemoveVip()
			target:getPosition():sendMagicEffect(CONST_ME_MAGIC_RED)
			player:sendTextMessage(MESSAGE_STATUS, string.format("You removed all VIP days from %s.", targetName))
		else
			player:sendTextMessage(MESSAGE_STATUS, string.format("%s lost %s VIP day(s) and now has %s VIP day(s).", targetName, amount, target:getVipDays()))
		end
	elseif action == "remove" then
		if not removeDays(player, target, allDays) then
			return true
		end
		target:onRemoveVip()
		target:getPosition():sendMagicEffect(CONST_ME_MAGIC_RED)
		player:sendTextMessage(MESSAGE_STATUS, string.format("You removed all VIP days from %s.", targetName))
	else
		player:sendTextMessage(MESSAGE_LOOK, "Action is required.\nUsage:\n/vip <action>, <name>, [, <value>]\n\nAvailable actions:\ncheck, adddays, removedays, remove")
		return true
	end
	return true
end

vipGod:separator(" ")
vipGod:groupType("god")
vipGod:register()
