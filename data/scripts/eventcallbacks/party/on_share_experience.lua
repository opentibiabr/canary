local callback = EventCallback("PartyOnShareExperienceBaseEvent")

function callback.partyOnShareExperience(party, exp)
	local uniqueVocationsCount = party:getUniqueVocationsCount()
	local partySize = party:getMemberCount() + 1

	local sharedExperienceMultiplier = 2
	if uniqueVocationsCount == 1 then
		sharedExperienceMultiplier = 1.2
	elseif uniqueVocationsCount == 2 then
		sharedExperienceMultiplier = 1.35
	elseif uniqueVocationsCount == 3 then
		sharedExperienceMultiplier = 1.7
	end

	return math.ceil((exp * sharedExperienceMultiplier) / partySize)
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
