local callback = EventCallback("PlayerOnItemMovedBaseEvent")

function callback.playerOnItemMoved(player, item, count, fromPosition, toPosition, fromCylinder, toCylinder)
	if IsRunningGlobalDatapack() then
		-- The Secret Library Quest
		if toPosition == Position(32460, 32928, 7) and item.itemid == 3578 then
			toPosition:sendMagicEffect(CONST_ME_HEARTS)
			player:say("You feed the turtle, now you may pass.", TALKTYPE_MONSTER_SAY)
			Game.setStorageValue(Storage.Quest.U11_80.TheSecretLibrary.SmallIslands.Turtle, os.time() + 10 * 60)
			item:remove(1)
		end

		-- Cults of Tibia begin
		local frompos = Position(33023, 31904, 14)
		local topos = Position(33052, 31932, 15)
		local removeItem = false
		if player:getPosition():isInRange(frompos, topos) and item:getId() == 23729 then
			local tile = Tile(toPosition)
			if tile then
				local tileBoss = tile:getTopCreature()
				if tileBoss and tileBoss:isMonster() then
					if tileBoss:getName():lower() == "the remorseless corruptor" then
						tileBoss:addHealth(-17000)
						tileBoss:remove()
						local monster = Game.createMonster("The Corruptor of Souls", toPosition)
						if not monster then
							return false
						end
						removeItem = true
						monster:registerEvent("CheckTile")
						if Game.getStorageValue("healthSoul") > 0 then
							monster:addHealth(-(monster:getHealth() - Game.getStorageValue("healthSoul")))
						end
						Game.setStorageValue("CheckTile", os.time() + 30)
					elseif tileBoss:getName():lower() == "the corruptor of souls" then
						Game.setStorageValue("CheckTile", os.time() + 30)
						removeItem = true
					end
				end
			end
			if removeItem then
				item:remove(1)
			end
		end
		-- Cults of Tibia end
	end
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
