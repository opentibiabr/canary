local callback = EventCallback("PartyOnLeaveBaseEvent")

function callback.partyOnLeave(party, player)
	local playerUid = player:getGuid()
	local members = party:getMembers()
	table.insert(members, party:getLeader())
	local memberUids = {}
	for _, member in ipairs(members) do
		if member:getGuid() ~= playerUid then
			table.insert(memberUids, member:getGuid())
		end
	end

	addEvent(function(playerFuncUid, memberUidsTableEvent)
		local playerEvent = Player(playerFuncUid)
		if playerEvent then
			playerEvent:updateHazard()
		end

		for _, memberUid in ipairs(memberUidsTableEvent) do
			local member = Player(memberUid)
			if member then
				local memberParty = member:getParty()
				if memberParty then
					memberParty:refreshHazard()
					return -- Only one player needs to refresh the hazard for the party
				end
			end
		end
	end, 100, playerUid, memberUids)
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
