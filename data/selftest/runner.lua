-- Runs tests inside the server, without a client. The guide is docs/development/self-tests.md.
--
-- Nothing here is loaded with the server. Who wants to run the tests loads this file with dofile, and it reads the suites again.
-- Everything is in the table SelfTest.

-- "slots" has the events that the tests registered, which are in the server until the scripts are loaded again. See events.lua.
SelfTest = { slots = SelfTest and SelfTest.slots or {} }

local directory = CORE_DIRECTORY .. "/selftest"

-- The files of the folder "suites", in the order of the report.
local suiteFiles = {
	"conditions",
	"vocations",
	"accounts",
	"event-callbacks",
	"creature-events",
	"global-events",
	"actions",
	"move-events",
	"equipment",
	"map-items",
	"weapons",
	"spells",
	"talkactions",
	"scripts",
	"monsters",
	"npcs",
	"timers",
	"raids",
	"chat",
	"reload",
}

-- All times are in milliseconds.
local tickInterval = 100
-- What a longer pause between two of them counts.
local maxPause = 500
local defaultTimeout = 30000
local maxParallelTests = 24

local suites = {}
local run = nil

-- Registry

-- What the report adds to the name of a skipped test that needs a client. The script of the CI looks for it.
local needsClientMark = "(needs a client)"

local Suite = {}
Suite.__index = Suite

-- Adds a test. The body receives the context "t", described in context.lua.
-- Options: "timeout", in milliseconds, and "exclusive", for a test that cannot run together with others.
function Suite:test(name, options, body)
	if type(options) == "function" then
		options, body = {}, options
	end
	assert(type(name) == "string" and type(body) == "function", "a test needs a name and a function")
	assert(not name:find(": ", 1, true), "the name of a test cannot have ': ', which ends the name in the report")
	assert(not name:find("[\r\n]"), "the name of a test has only one line")
	assert(not name:find(needsClientMark, 1, true), "only the runner says that a test needs a client")
	for _, test in ipairs(self.tests) do
		assert(test.name ~= name, string.format("the suite '%s' has two tests with the name '%s'", self.name, name))
	end
	self.tests[#self.tests + 1] = {
		suite = self,
		name = name,
		body = body,
		timeout = options.timeout or defaultTimeout,
		exclusive = options.exclusive or self.exclusive,
	}
end

-- Adds a suite. The function receives it and adds the tests.
-- Options: "description", for the list. "onDemand", for what a server with players should not run, such as a reload: "all" leaves it
-- out, and the command only runs it when it can use /reload. "exclusive", for all of its tests.
function SelfTest.suite(name, options, define)
	if type(options) == "function" then
		options, define = {}, options
	end
	assert(type(name) == "string" and type(define) == "function", "a suite needs a name and a function")
	assert(name:match("^[%l%d-]+$"), "the name of a suite has only small letters, numbers and '-'")
	for _, suite in ipairs(suites) do
		assert(suite.name ~= name, string.format("there are two suites with the name '%s'", name))
	end
	local suite = setmetatable({
		name = name,
		description = options.description or "",
		onDemand = options.onDemand or false,
		exclusive = options.exclusive or false,
		tests = {},
	}, Suite)
	define(suite)
	suites[#suites + 1] = suite
end

function SelfTest.getSuites()
	return suites
end

-- Finds the suites of a text such as "conditions, vocations". "all" is every suite that is not on demand, and "full" is every
-- suite. Without a text it is "all". Returns nil and the reason when a name does not exist.
function SelfTest.select(text)
	local wanted = {}
	for word in text:lower():gmatch("[^%s,]+") do
		local found = false
		for _, suite in ipairs(suites) do
			if word == "full" or (word == "all" and not suite.onDemand) or word == suite.name then
				wanted[suite] = true
				found = true
			end
		end
		if not found then
			return nil, string.format("There is no suite with the name '%s'.", word)
		end
	end
	if not next(wanted) then
		return SelfTest.select("all")
	end

	local selected = {}
	for _, suite in ipairs(suites) do
		if wanted[suite] then
			selected[#selected + 1] = suite
		end
	end
	return selected
end

-- Report

-- Each event is one line of the log, because the script of the CI reads them. They are always in the level "info": in that
-- script a line of the level "error" is a problem of the server, not of a test.
local function report(kind, text)
	text = text:gsub("%s*[\r\n]+%s*", " | ")
	logger.info("[selftest] {} {}", kind, text)
	if run.onReport then
		local delivered, problem = pcall(run.onReport, kind, text)
		if not delivered then
			run.onReport = nil
			logger.warn("[selftest] the report stopped: {}", tostring(problem))
		end
	end
end

local function fullName(test)
	return test.suite.name .. " > " .. test.name
end

-- Scheduler

-- The time that the server worked since the run started, in milliseconds. The waits and the limits use it: a machine that stops for
-- some seconds gives the server no chance to work, so a long pause counts as a short one.
function SelfTest.clock()
	return run.clock
end

local function advanceClock()
	local now = systemTime()
	run.clock = run.clock + math.min(now - run.tickedAt, maxPause)
	run.tickedAt = now
end

-- A test is a coroutine that asks to sleep, or to run a function out of it. One timer wakes all of them.
local function newThread(test)
	return coroutine.wrap(function()
		local passed, failure = xpcall(function()
			test.context:enter()
			test.body(test.context)
			test.context:checkCallbacks()
		end, SelfTest.toFailure)
		return "ended", not passed and failure or nil
	end)
end

local function finish(test, failure)
	run.active[test] = nil
	run.activeCount = run.activeCount - 1

	-- A cleanup can also make the server call a function of the test, and then a check of it can fail.
	local problem = test.context:close()
	if not failure or failure.isSkip then
		failure = problem and { message = problem } or test.context.callbackFailure or failure
	end

	local time = systemTime() - test.startedAt
	if not failure then
		run.passed = run.passed + 1
		report("PASS", string.format("%s (%d ms)", fullName(test), time))
	elseif failure.isSkip then
		run.skipped = run.skipped + 1
		-- The script of the CI accepts only the tests that need a client.
		report("SKIP", string.format("%s%s: %s", fullName(test), failure.needsClient and " " .. needsClientMark or "", failure.message))
	else
		run.failed = run.failed + 1
		report("FAIL", string.format("%s (%d ms): %s", fullName(test), time, failure.message))
	end
end

local function resume(test)
	local request, value = test.thread()
	while request == "call" do
		request, value = test.thread(xpcall(value, SelfTest.toFailure))
	end
	if request == "ended" then
		finish(test, value)
	else
		test.wakesAt = run.clock + value
	end
end

local function start(test)
	test.startedAt = systemTime()
	test.wakesAt = run.clock
	test.deadline = run.clock + test.timeout
	test.context = SelfTest.newContext(run.playerId, function(text)
		report("EXPECT", string.format("%s: %s", fullName(test), text))
	end)
	test.thread = newThread(test)
	run.active[test] = true
	run.activeCount = run.activeCount + 1
	if run.isVerbose then
		report("RUN", fullName(test))
	end
	resume(test)
end

local function wakeTests()
	for _, test in ipairs(run.tests) do
		if run.active[test] and run.clock >= test.wakesAt then
			resume(test)
		end
		if run.active[test] and run.clock >= test.deadline then
			finish(test, { message = string.format("timed out after %d ms", test.timeout) })
		end
	end
end

local function startTests()
	while run.next <= #run.tests do
		local test = run.tests[run.next]
		if run.activeCount >= (test.exclusive and 1 or maxParallelTests) then
			return
		end
		run.next = run.next + 1
		start(test)
	end
end

local function tick()
	advanceClock()
	wakeTests()
	startTests()
	if run.activeCount > 0 or run.next <= #run.tests then
		addEvent(tick, tickInterval)
		return
	end

	report("DONE", string.format("passed=%d failed=%d skipped=%d", run.passed, run.failed, run.skipped))
	run = nil
end

function SelfTest.isRunning()
	return run ~= nil
end

-- Runs the tests of the suites that SelfTest.select found.
-- Options: "onReport" receives the kind and the text of each line of the report. "verbose" also reports when a test starts.
-- "playerId" is the player who asked for the tests.
function SelfTest.run(selected, options)
	assert(not run, "the tests are already running")
	options = options or {}

	local shared, exclusive, names = {}, {}, {}
	for _, suite in ipairs(selected) do
		names[#names + 1] = suite.name
		for _, test in ipairs(suite.tests) do
			local group = test.exclusive and exclusive or shared
			group[#group + 1] = test
		end
	end
	-- The exclusive tests are the last ones, one at a time.
	for _, test in ipairs(exclusive) do
		shared[#shared + 1] = test
	end

	run = {
		tests = shared,
		clock = 0,
		tickedAt = systemTime(),
		next = 1,
		active = {},
		activeCount = 0,
		passed = 0,
		failed = 0,
		skipped = 0,
		onReport = options.onReport,
		isVerbose = options.verbose,
		playerId = options.playerId,
	}
	report("START", string.format("tests=%d suites=%s", #run.tests, table.concat(names, ",")))
	addEvent(tick, tickInterval)
end

dofile(directory .. "/context.lua")
dofile(directory .. "/events.lua")
for _, name in ipairs(suiteFiles) do
	dofile(directory .. "/suites/" .. name .. ".lua")
end
