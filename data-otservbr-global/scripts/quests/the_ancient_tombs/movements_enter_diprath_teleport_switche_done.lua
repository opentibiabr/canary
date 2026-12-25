local enterDiprathTeleport = MoveEvent()

function enterDiprathTeleport.onStepIn(creature, item, position, fromPosition)
	local player = creature:getPlayer()
	if not player then
		return true
	end

	local destination = Position(33083, 32568, 14)
	-- The count starts at -1, so all eleven levers make 10
	if player:getStorageValue(Storage.Quest.U7_4.TheAncientTombs.DiprathSwitchesGlobalStorage) < 10 then
		player:teleportTo(fromPosition, true)
		fromPosition:sendMagicEffect(CONST_ME_TELEPORT)
	else
		player:teleportTo(destination)
		destination:sendMagicEffect(CONST_ME_TELEPORT)
		if player:getStorageValue(Storage.Quest.U7_4.TheAncientTombs.DiphtrahsTreasure) < 2 then
			player:setStorageValue(Storage.Quest.U7_4.TheAncientTombs.DiphtrahsTreasure, 2)
		end
	end

	return true
end

enterDiprathTeleport:type("stepin")
enterDiprathTeleport:uid(50137)
enterDiprathTeleport:register()
