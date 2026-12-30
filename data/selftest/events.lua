-- The functions that a test registers for the events of the server.
--
-- The server cannot remove an event, so a registration stays until the scripts are loaded again. For this reason a test does not
-- register its own function: it takes a slot, which calls the function while the test runs and does nothing after it. A free slot is
-- used again, also by the next run, so running the tests many times does not add events.

local Context = SelfTest.Context

-- What a free slot answers: nothing is refused and no value changes.

local function accept()
	return true
end

local function keepDamage(_, _, primaryDamage, primaryType, secondaryDamage, secondaryType)
	return primaryDamage, primaryType, secondaryDamage, secondaryType
end

-- Returns the name of the slot, which is the name of the event in the server. "register" receives this name and the function.
local function takeSlot(t, kind, idle, action, register)
	local slots = SelfTest.slots[kind] or {}
	SelfTest.slots[kind] = slots

	local slot
	for _, candidate in ipairs(slots) do
		if not candidate.action then
			slot = candidate
			break
		end
	end
	if not slot then
		slot = { name = string.format("SelfTest %s #%d", kind, #slots + 1) }
		slots[#slots + 1] = slot
		t:main(function()
			register(slot.name, function(...)
				return (slot.action or idle)(...)
			end)
		end)
	end

	slot.action = t:callback(action)
	t:cleanup(function()
		slot.action = nil
	end)
	return slot.name
end

-- Registers a creature event, such as "onDeath", and returns its name for creature:registerEvent(name).
-- The events "onLogin", "onLogout" and "onAdvance" run for every player, so the function must look at who it is.
function Context:creatureEvent(eventName, action)
	local idle = (eventName == "onHealthChange" or eventName == "onManaChange") and keepDamage or accept
	return takeSlot(self, eventName, idle, action, function(name, run)
		local event = CreatureEvent(name)
		event[eventName] = run
		-- The answer is false also when it takes the place of an event that a reload left without a script.
		event:register()
	end)
end

-- Registers an event callback, such as "creatureOnTargetCombat". The default priority is 0. It runs for everything that happens in
-- the server, so the function must look at who it is and answer as usual for the others.
function Context:eventCallback(eventName, action, priority)
	priority = priority or 0
	return takeSlot(self, eventName .. " " .. priority, accept, action, function(name, run)
		local callback = EventCallback(name)
		callback[eventName] = run
		callback:priority(priority)
		self:equal(callback:register(), true, "the event callback " .. name .. " is registered")
	end)
end

-- Registers a global event that runs again and again with this interval, in milliseconds. The first time can be early, because the
-- slot can be older than the test, and also up to one interval of another event late.
function Context:globalEvent(interval, action)
	return takeSlot(self, "onThink " .. interval, accept, action, function(name, run)
		local event = GlobalEvent(name)
		event.onThink = run
		event:interval(interval)
		self:equal(event:register(), true, "the global event " .. name .. " is registered")
	end)
end

-- Waits until an event keeps its interval two times in a row, which an event that is there twice never does. "times" is the list
-- where the event writes systemTime().
-- One call too early or too late is normal: a server that was busy runs the calls that it missed one after the other.
function Context:waitForPace(times, interval)
	self:waitUntil(string.format("it runs every %d ms", interval), 30000, function()
		if #times < 3 then
			return false
		end
		for index = #times - 1, #times do
			if math.abs(times[index] - times[index - 1] - interval) > interval * 0.3 then
				return false
			end
		end
		return true
	end)
end
