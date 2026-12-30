local callback = EventCallback("CreatureOnTargetCombatBaseEvent")

function callback.creatureOnTargetCombat(creature, target)
	if not creature then
		return true
	end

	if (target:isMonster() and creature:isPlayer() and target:getMaster() == creature) or (creature:isMonster() and target:isPlayer() and creature:getMaster() == target) then
		return RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE
	end

	if not IsRetroPVP() or PARTY_PROTECTION ~= 0 then
		if creature:isPlayer() and target:isPlayer() then
			local party = creature:getParty()
			if party then
				local targetParty = target:getParty()
				if targetParty and targetParty == party then
					return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER
				end
			end
		end
	end

	if not IsExpertPVP() and (not IsRetroPVP() or ADVANCED_SECURE_MODE ~= 0) then
		if creature:isPlayer() and target:isPlayer() then
			if creature:hasSecureMode() then
				return RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER
			end
		end
	end

	creature:addEventStamina(target)
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
