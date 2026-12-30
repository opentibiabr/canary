local vortexId = 28673
local actionId = 4951

local creaturescripts_library_mazzinor = CreatureEvent("mazzinorDeath")

function creaturescripts_library_mazzinor.onDeath(creature, corpse, killer, mostDamageKiller, unjustified, mostDamageUnjustified)
	local cPos = creature:getPosition()
	if creature:getName():lower() == "wild knowledge" then
		local vortex = Game.createItem(vortexId, 1, cPos)
		if vortex then
			vortex:setActionId(actionId)
			addEvent(function(cPos)
				local item = Tile(cPos):getItemById(vortexId)
				if item then
					item:remove()
				end
			end, 1 * 1000 * 60, cPos)
		end
	end
end

creaturescripts_library_mazzinor:register()

local creaturescripts_library_mazzinor = CreatureEvent("mazzinorHealth")

function creaturescripts_library_mazzinor.onHealthChange(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
	-- The damage must keep hurting: no script gives the players a way to end this event, so healing here makes the boss immortal
	creature:addHealth(primaryType == COMBAT_HEALING and primaryDamage or -primaryDamage)
	primaryDamage = 0
	secondaryDamage = 0
	return primaryDamage, primaryType, secondaryDamage, secondaryType
end

creaturescripts_library_mazzinor:register()
