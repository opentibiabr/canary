local callback = EventCallback("PartyOnJoinBaseEvent")

function callback.partyOnJoin(party, player)
	local playerUid = player:getGuid()
	addEvent(function(playerFuncUid)
		local playerEvent = Player(playerFuncUid)
		if not playerEvent then
			return
		end
		local currentParty = playerEvent:getParty()
		if not currentParty then
			return
		end
		currentParty:refreshHazard()
	end, 100, playerUid)
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
