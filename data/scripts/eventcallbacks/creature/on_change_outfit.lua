local callback = EventCallback("CreatureOnChangeOutfitBaseEvent")

function callback.creatureOnChangeOutfit(creature, outfit)
	if creature:isPlayer() then
		local familiarLookType = creature:getFamiliarLooktype()
		if familiarLookType ~= 0 then
			for _, summon in pairs(creature:getSummons()) do
				if summon:getType():familiar() then
					if summon:getOutfit().lookType ~= familiarLookType then
						summon:setOutfit({ lookType = familiarLookType })
					end
					break
				end
			end
		end
	end
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
