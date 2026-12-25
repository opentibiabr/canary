local enterThalasTeleport = MoveEvent()

function enterThalasTeleport.onStepIn(creature, item, position, fromPosition)
	local player = creature:getPlayer()
	if not player then
		return true
	end

	-- The count starts at -1, so all eight levers make 7
	if player:getStorageValue(Storage.Quest.U7_4.TheAncientTombs.ThalasSwitchesGlobalStorage) < 7 then
		player:teleportTo(fromPosition, true)
		fromPosition:sendMagicEffect(CONST_ME_TELEPORT)
		return true
	end

	local destination = Position(33367, 32805, 14)
	player:teleportTo(Position(33367, 32805, 14))
	destination:sendMagicEffect(CONST_ME_TELEPORT)
	if player:getStorageValue(Storage.Quest.U7_4.TheAncientTombs.ThalasTreasure) < 1 then
		player:setStorageValue(Storage.Quest.U7_4.TheAncientTombs.ThalasTreasure, 1)
	end
	return true
end

enterThalasTeleport:type("stepin")
enterThalasTeleport:uid(50135)
enterThalasTeleport:register()
