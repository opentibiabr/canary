local premiumScroll = Action()

function premiumScroll.onUse(player, item, fromPosition, target, toPosition, isHotkey)
	local maxDays = 365
	if player:getPremiumDays() <= maxDays then
		if not player:addPremiumDays(30) then
			player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
			return true
		end
		item:remove(1)
		player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "You have activated your 30 day premium time, relog to make it effective.")
		player:getPosition():sendMagicEffect(CONST_ME_TELEPORT)
	else
		player:sendCancelMessage("You can not buy more than " .. maxDays .. " days of premium account.")
	end
	return true
end

premiumScroll:id(14758)
premiumScroll:register()
