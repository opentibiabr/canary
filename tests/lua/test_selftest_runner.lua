-- The runner of data/selftest without a server: order, waits, time limits, cleanups and the report.
-- Run from the repository root with: lua tests/lua/test_selftest_runner.lua

CORE_DIRECTORY = "data"

-- A clock and a timer that this file moves.
local now = 0
local timers = {}

function systemTime()
	return now
end

function addEvent(callback, delay)
	timers[#timers + 1] = { callback = callback, time = now + delay }
end

local lines = {}
logger = {
	info = function(_, kind, text)
		lines[#lines + 1] = kind .. " " .. text
	end,
	warn = function(_, text)
		error("unexpected warning: " .. text)
	end,
}

-- The suites of the server need the server.
local loadFile = dofile
function dofile(path)
	if not path:find("/suites/", 1, true) then
		return loadFile(path)
	end
end

local function run(define, options)
	now, timers, lines = 0, {}, {}
	dofile("data/selftest/runner.lua")
	define()
	SelfTest.run(assert(SelfTest.select("full")), options)
	assert(SelfTest.isRunning())
	while timers[1] do
		local first = 1
		for index, timer in ipairs(timers) do
			if timer.time < timers[first].time then
				first = index
			end
		end
		local timer = table.remove(timers, first)
		now = math.max(now, timer.time)
		timer.callback()
	end
	assert(not SelfTest.isRunning())
	return lines
end

local function expect(expected)
	for index = 1, math.max(#expected, #lines) do
		if expected[index] ~= lines[index] then
			error(string.format("line %d: expected '%s', got '%s'", index, tostring(expected[index]), tostring(lines[index])), 2)
		end
	end
end

-- Results, waits and the order: the exclusive test is the last one.
run(function()
	SelfTest.suite("a", function(suite)
		suite:test("alone", { exclusive = true }, function(t)
			t:equal(1, 1)
		end)
		suite:test("slow", function(t)
			t:sleep(1000)
		end)
		suite:test("skipped", function(t)
			t:skip("no reason")
		end)
		suite:test("played", function(t)
			t:caller()
		end)
		suite:test("fast", function() end)
	end)
end)
expect({
	"START tests=5 suites=a",
	"SKIP a > skipped: no reason",
	"SKIP a > played (needs a client): a player must run it with /selftest",
	"PASS a > fast (0 ms)",
	"PASS a > slow (1000 ms)",
	"PASS a > alone (0 ms)",
	"DONE passed=3 failed=0 skipped=2",
})

-- A problem ends only its own test, and the cleanups always run, the last one first.
local order = {}
run(function()
	SelfTest.suite("a", function(suite)
		suite:test("fails", function(t)
			for number = 1, 3 do
				t:cleanup(function()
					order[#order + 1] = number
				end)
			end
			t:equal("x", "y", "the letter")
		end)
		suite:test("never ends", { timeout = 500 }, function(t)
			t:cleanup(function()
				order[#order + 1] = "timeout"
			end)
			t:sleep(60000)
		end)
		suite:test("raises", function()
			error("some problem\nin two lines", 0)
		end)
		suite:test("bad cleanup", function(t)
			t:cleanup(function()
				error("not clean", 0)
			end)
		end)
		suite:test("waits too long", function(t)
			t:waitUntil("it happens", 300, function() end)
		end)
		suite:test("callback", function(t)
			local callback = t:callback(function()
				t:truthy(false)
			end)
			callback()
			t:sleep(100)
		end)
		for _, ending in ipairs({ "pass", "skip", "fail" }) do
			suite:test("late callback, " .. ending, { exclusive = true }, function(t)
				t:cleanup(t:callback(function()
					t:fail("in the cleanup")
				end))
				if ending ~= "pass" then
					t[ending](t, "the first problem")
				end
			end)
		end
	end)
end)
expect({
	"START tests=9 suites=a",
	"FAIL a > fails (0 ms): the letter: expected 'y', got 'x'",
	"FAIL a > raises (0 ms): script error: some problem | in two lines",
	"FAIL a > bad cleanup (0 ms): the cleanup failed: not clean",
	"FAIL a > callback (100 ms): expected a true value, got false",
	"FAIL a > waits too long (300 ms): waited 300 ms until it happens",
	"FAIL a > never ends (500 ms): timed out after 500 ms",
	"FAIL a > late callback, pass (0 ms): in the cleanup",
	"FAIL a > late callback, skip (0 ms): in the cleanup",
	"FAIL a > late callback, fail (0 ms): the first problem",
	"DONE passed=0 failed=9 skipped=0",
})

-- The script of the CI must find the name of the test in each line of the report.
SelfTest.suite("names", function(suite)
	for _, name in ipairs({ "a: b", "a:\nb", "a (needs a client)" }) do
		assert(not pcall(suite.test, suite, name, function() end), name)
	end
	suite:test("a (b)", function() end)
end)

assert(table.concat(order, ",") == "3,2,1,timeout", table.concat(order, ","))

-- Functions out of the coroutine, the announcement of a log line and the reader of the report.
local heard = {}
run(function()
	SelfTest.suite("a", { onDemand = true }, function(suite)
		suite:test("main", function(t)
			local inside = coroutine.running()
			local outside, second = t:main(function()
				return coroutine.running(), 2
			end)
			t:notEqual(outside, inside)
			t:equal(second, 2)
			t:expectLog("some warning")
			t:raises(function()
				error("some text")
			end, "some text")
			t:main(function()
				t:fail("out of the coroutine")
			end)
		end)
	end)
	SelfTest.suite("b", function() end)
	assert(#SelfTest.select("") == 1, "a suite on demand is not in 'all'")
	assert(#SelfTest.select("all, a") == 2)
	assert(select(2, SelfTest.select("a, c")):find("'c'", 1, true))
end, {
	verbose = true,
	onReport = function(kind)
		heard[#heard + 1] = kind
	end,
})
expect({
	"START tests=1 suites=a,b",
	"RUN a > main",
	"EXPECT a > main: some warning",
	"FAIL a > main (0 ms): out of the coroutine",
	"DONE passed=0 failed=1 skipped=0",
})
assert(table.concat(heard, " ") == "START RUN EXPECT FAIL DONE", table.concat(heard, " "))

-- The elements of an XML text: the order of the attributes, the lines and the end of the element do not matter.
local elements = {}
for element, attributes in SelfTest.eachElement('<a><B id="1" /><c\n\tname="x y" id="2">text</c><b id = \'3\'></b></a>') do
	elements[#elements + 1] = string.format("%s %s %s", element, attributes.id, tostring(attributes.name))
end
assert(table.concat(elements, ", ") == "b 1 nil, c 2 x y, b 3 nil", table.concat(elements, ", "))

-- A long pause of the server is not the time of a test.
run(function()
	SelfTest.suite("a", function(suite)
		suite:test("paused", { timeout = 2000 }, function(t)
			local isDone = false
			addEvent(function()
				now = now + 60000
			end, 150)
			addEvent(function()
				isDone = true
			end, 1200)
			t:waitUntil("it happens", 1000, function()
				return isDone
			end)
		end)
	end)
end)
assert(lines[#lines] == "DONE passed=1 failed=0 skipped=0", table.concat(lines, "\n"))

-- The events: a slot is used again by the next test and by the next run, and it does nothing while it is free.
local registered = {}
function CreatureEvent(name)
	return {
		register = function(event)
			registered[#registered + 1] = event
			event.name = name
			return true
		end,
	}
end

local calls = {}
local function useEvents()
	SelfTest.suite("a", function(suite)
		for number = 1, 2 do
			suite:test("test " .. number, { exclusive = true }, function(t)
				local name = t:creatureEvent("onDeath", function()
					calls[#calls + 1] = number
					return false
				end)
				t:equal(name, "SelfTest onDeath #1")
				t:equal(registered[1].onDeath(), false)
				t:equal(t:creatureEvent("onDeath", function() end), "SelfTest onDeath #2")
			end)
		end
	end)
end
for _ = 1, 2 do
	run(useEvents)
	assert(lines[#lines] == "DONE passed=2 failed=0 skipped=0", table.concat(lines, "\n"))
	assert(#registered == 2, "the second run registers nothing")
end
assert(table.concat(calls, " ") == "1 2 1 2", table.concat(calls, " "))
assert(registered[1].onDeath() == true, "a free slot accepts")
assert(#calls == 4, "a free slot does not run the test")

print("The runner of the self tests works.")
