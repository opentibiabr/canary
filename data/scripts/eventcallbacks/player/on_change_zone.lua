local callback = EventCallback("PlayerOnChangeZoneBaseEvent")

function callback.playerOnChangeZone(player, zone)
	if player:isPremium() then
		local event = staminaBonus.eventsPz[player:getId()]

		if configManager.getBoolean(configKeys.STAMINA_PZ) then
			if zone == ZONE_PROTECTION then
				local stamina = player:getStamina()
				if stamina < 2520 then
					if not event then
						local delay = configManager.getNumber(configKeys.STAMINA_ORANGE_DELAY)
						if stamina > 2340 and stamina <= 2520 then
							delay = configManager.getNumber(configKeys.STAMINA_GREEN_DELAY)
						end

						local message = string.format("In protection zone. Recharging %i stamina every %i minutes.", configManager.getNumber(configKeys.STAMINA_PZ_GAIN), delay)
						player:sendTextMessage(MESSAGE_FAILURE, message)
						staminaBonus.eventsPz[player:getId()] = addEvent(addStamina, delay * 60 * 1000, nil, player:getId(), delay * 60 * 1000)
					end
				end
			else
				if event then
					player:sendTextMessage(MESSAGE_FAILURE, "You are no longer refilling stamina, since you left a regeneration zone.")
					stopEvent(event)
					staminaBonus.eventsPz[player:getId()] = nil
				end
			end
			return not configManager.getBoolean(configKeys.STAMINA_PZ)
		end
	end
	return false
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
