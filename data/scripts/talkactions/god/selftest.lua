-- Runs the tests of data/selftest in the server. The guide is docs/development/self-tests.md.

-- This file runs again when the scripts are loaded again, and then the events that the tests registered are gone.
if SelfTest then
	SelfTest.slots = {}
end

local usage = "Usage: /selftest [all | full | list | suite, suite...] [force]"

-- Reads the tests again, so an edited suite does not need a reload.
local function loadSelfTests()
	dofile(CORE_DIRECTORY .. "/selftest/runner.lua")
	return SelfTest
end

local function listSuites()
	local lines = { usage }
	for _, suite in ipairs(loadSelfTests().getSuites()) do
		lines[#lines + 1] = string.format("%s: %s (%d tests%s)", suite.name, suite.description, #suite.tests, suite.onDemand and ", not in 'all'" or "")
	end
	return table.concat(lines, "\n")
end

-- Separates "force" from the names of the suites.
local function readParameters(param)
	local isForced = false
	local names = {}
	for word in param:lower():gmatch("[^%s,]+") do
		if word == "force" then
			isForced = true
		else
			names[#names + 1] = word
		end
	end
	return table.concat(names, ","), isForced
end

-- The suites on demand load parts of the server again, so they have the rules of /reload. Returns the reason when they cannot run.
local function prepareReload(suites)
	local names = {}
	for _, suite in ipairs(suites) do
		if suite.onDemand then
			names[#names + 1] = suite.name
		end
	end
	if #names == 0 then
		return nil
	end
	if not configManager.getBoolean(configKeys.ALLOW_RELOAD) then
		return string.format("These suites need allowReload = true in config.lua: %s.", table.concat(names, ", "))
	end

	saveServer()
	if not SaveHirelings() then
		return "The hirelings could not be saved, see the server log."
	end
	return nil
end

local talkaction = TalkAction("/selftest")

function talkaction.onSay(player, words, param)
	-- create log
	logCommand(player, words, param)

	if SelfTest and SelfTest.isRunning() then
		player:sendTextMessage(MESSAGE_ADMINISTRATOR, "The self tests are already running.")
		return true
	end

	local names, isForced = readParameters(param)
	if names == "list" then
		player:showTextDialog(2819, listSuites())
		return true
	end

	if Game.getPlayerCount() > 1 and not isForced then
		player:sendTextMessage(MESSAGE_ADMINISTRATOR, "Other players are online, and the tests create monsters and can reload scripts. Add 'force' to run them anyway.")
		return true
	end

	local selfTest = loadSelfTests()
	local suites, problem = selfTest.select(names)
	if not suites then
		player:sendTextMessage(MESSAGE_ADMINISTRATOR, problem .. " " .. usage)
		return true
	end

	problem = prepareReload(suites)
	if problem then
		player:sendTextMessage(MESSAGE_ADMINISTRATOR, "The self tests did not start. " .. problem)
		return true
	end

	local playerId = player:getId()
	selfTest.run(suites, {
		playerId = playerId,
		onReport = function(kind, text)
			-- The player can leave before the end. The log of the server has the complete report.
			local reader = Player(playerId)
			if reader and kind ~= "EXPECT" then
				reader:sendTextMessage(kind == "DONE" and MESSAGE_ADMINISTRATOR or MESSAGE_EVENT_ADVANCE, string.format("[selftest] %s %s", kind, text))
			end
		end,
	})
	return true
end

talkaction:separator(" ")
talkaction:groupType("god")
talkaction:register()
