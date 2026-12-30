local callback = EventCallback("PlayerOnTurnBaseEvent")

function callback.playerOnTurn(player, direction)
	if player:getGroup():getAccess() and player:getDirection() == direction then
		local nextPosition = player:getPosition()
		nextPosition:getNextPosition(direction)
		player:teleportTo(nextPosition, true)
	end

	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
