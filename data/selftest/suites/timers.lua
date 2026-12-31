-- The functions that run later: addEvent and stopEvent. The body of a test is a coroutine, so these calls come from one, except
-- inside of t:main.

local function waitForCall(t, calls)
	t:waitUntil("the function runs", 10000, function()
		return #calls > 0
	end)
end

-- Schedules a function that writes what it receives, and waits for it.
local function receive(t, ...)
	local calls = {}
	addEvent(function(...)
		calls[#calls + 1] = { count = select("#", ...), ... }
	end, 100, ...)
	t:equal(#calls, 0, "it does not run at once")
	waitForCall(t, calls)
	return calls[1]
end

SelfTest.suite("timers", { description = "addEvent and stopEvent" }, function(suite)
	suite:test("a coroutine sends a position", function(t)
		local received = receive(t, Position(1, 2, 3))
		t:equal(received.count, 1)
		t:equal(received[1], Position(1, 2, 3))
	end)

	suite:test("a coroutine started with coroutine.resume sends a position", function(t)
		local calls = {}
		local thread = coroutine.create(function()
			return addEvent(function(...)
				calls[#calls + 1] = { ... }
			end, 100, "first", Position(1, 2, 3))
		end)
		local resumed, event = coroutine.resume(thread)
		t:equal(resumed, true)
		t:truthy(event, "the server accepts the call")
		waitForCall(t, calls)
		t:equal(calls[1][1], "first")
		t:equal(calls[1][2], Position(1, 2, 3))
	end)

	suite:test("the arguments keep their order and the empty ones", function(t)
		local received = receive(t, "first", nil, { 3 }, false, Position(1, 2, 3), nil)
		t:equal(received.count, 6)
		t:equal(received[1], "first")
		t:equal(received[2], nil)
		t:equal(received[3][1], 3)
		t:equal(received[4], false)
		t:equal(received[5], Position(1, 2, 3))
	end)

	suite:test("a function out of a coroutine sends a position", function(t)
		local calls = {}
		t:main(function()
			addEvent(function(...)
				calls[#calls + 1] = { ... }
			end, 100, "first", Position(1, 2, 3))
		end)
		waitForCall(t, calls)
		t:equal(calls[1][1], "first")
		t:equal(calls[1][2], Position(1, 2, 3))
	end)

	suite:test("a creature becomes its id", function(t)
		if not configManager.getBoolean(configKeys.CONVERT_UNSAFE_SCRIPTS) or not configManager.getBoolean(configKeys.WARN_UNSAFE_SCRIPTS) then
			t:skip("the server does not convert the unsafe arguments")
		end
		local monster = t:monster()
		t:expectLog("Argument #4 is unsafe")
		local received = receive(t, "first", monster)
		t:equal(received[1], "first")
		t:equal(received[2], monster:getId())
	end)

	suite:test("a call without the time runs", function(t)
		local calls = {}
		addEvent(function(...)
			calls[#calls + 1] = select("#", ...)
		end)
		waitForCall(t, calls)
		t:equal(calls[1], 0)
	end)

	suite:test("a call without a function is refused", function(t)
		t:expectLog("callback parameter should be a function")
		t:equal(addEvent("not a function", 100, Position(1, 2, 3)), false)
	end)

	suite:test("a stopped event does not run", function(t)
		local calls = {}
		local event = addEvent(function()
			calls[#calls + 1] = true
		end, 500, Position(1, 2, 3))
		t:equal(stopEvent(event), true)
		t:sleep(1500)
		t:equal(#calls, 0)
		t:equal(stopEvent(event), false, "it is not there anymore")
	end)
end)
