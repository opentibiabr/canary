-- The events that belong to no creature: GlobalEvent with onThink. The daily events are in the suite "reload", because the server
-- looks at the times when it loads them.
--
-- The events of the shutdown, of the save and of the record of players are not here: to run them is to do these things.

local function waitForCalls(t, calls, count)
	t:waitUntil(string.format("it runs %d times", count), 20000, function()
		return #calls >= count
	end)
end

SelfTest.suite("global-events", { description = "events that run again and again" }, function(suite)
	suite:test("each event receives and keeps its own interval", { timeout = 90000 }, function(t)
		local times = { [1000] = {}, [2000] = {} }
		for interval, list in pairs(times) do
			t:globalEvent(interval, function(received)
				t:equal(received, interval)
				list[#list + 1] = systemTime()
				return true
			end)
		end
		for interval, list in pairs(times) do
			t:waitForPace(list, interval)
		end
	end)

	suite:test("an event registered by another one keeps its interval", { timeout = 90000 }, function(t)
		local first, second = {}, {}
		t:globalEvent(1000, function()
			if #first == 0 then
				t:globalEvent(1500, function()
					second[#second + 1] = systemTime()
					return true
				end)
			end
			first[#first + 1] = systemTime()
			return true
		end)
		t:waitForPace(first, 1000)
		t:waitForPace(second, 1500)
	end)

	suite:test("onThink that returns false writes an error and runs again", function(t)
		local calls = {}
		local name = t:globalEvent(1000, function()
			calls[#calls + 1] = true
			return #calls ~= 1
		end)
		t:expectLog("Failed to execute event: " .. name)
		waitForCalls(t, calls, 3)
	end)

	suite:test("a second event with the same name is refused", function(t)
		local calls = {}
		local name = t:globalEvent(1000, function()
			calls[#calls + 1] = "first"
			return true
		end)
		t:expectLog("Duplicate registered globalevent with name: " .. name)
		t:main(function()
			local event = GlobalEvent(name)
			event.onThink = function()
				calls[#calls + 1] = "second"
				return true
			end
			event:interval(1000)
			t:equal(event:register(), false)
		end)
		waitForCalls(t, calls, 3)
		for _, call in ipairs(calls) do
			t:equal(call, "first")
		end
	end)

	suite:test("onThink without an interval is refused", function(t)
		local name = "SelfTest without interval"
		t:expectLog("No interval for globalevent with name " .. name)
		t:main(function()
			local event = GlobalEvent(name)
			event.onThink = function()
				return true
			end
			t:equal(event:register(), false)
		end)
	end)

	suite:test("an event without a function is refused", function(t)
		t:expectLog("Failed to load event")
		t:main(function()
			local missing = GlobalEvent("SelfTest with a missing function")
			missing.onThink = nil
			missing:interval(1000)
			t:equal(missing:register(), false, "with a function that does not exist")

			local empty = GlobalEvent("SelfTest without a function")
			empty:interval(1000)
			t:equal(empty:register(), false, "without onThink")
		end)
	end)

	suite:test("onTime with a wrong time is refused", function(t)
		for _, time in ipairs({ "24:00", "12:60", "12:00:60", "12:00:00:00", "-1:00", "noon" }) do
			local name = "SelfTest at " .. time
			t:expectLog(string.format("Invalid time %s for globalevent with name: %s", time, name))
			t:main(function()
				local event = GlobalEvent(name)
				event.onTime = function()
					return false
				end
				t:equal(event:time(time), false, time)
			end)
		end
	end)
end)
