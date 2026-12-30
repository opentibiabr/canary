local callback = EventCallback("PlayerOnMoveCreatureBaseEvent")

function callback.playerOnMoveCreature(player, creature, fromPosition, toPosition)
	local pushedPlayer = creature:getPlayer()
	if pushedPlayer and _G.OnExerciseTraining[pushedPlayer:getId()] and not player:getGroup():hasFlag(PlayerFlag_CanPushAllCreatures) then
		player:sendCancelMessage(RETURNVALUE_NOTPOSSIBLE)
		return false
	end
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
