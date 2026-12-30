-- The XML raids. The rules are in docs/systems/raids.md.
--
-- The tests run a real raid of the data pack: the fastest one that only announces and creates single monsters. It can also start by
-- itself, or already be running, and then the test is skipped. To load the raids again is the only way to stop one.

local longestDelay = 5000

local function readFile(path)
	local file = io.open(path, "r")
	if not file then
		return ""
	end
	local text = file:read("*a")
	file:close()
	-- Without the comments, which can have old raids.
	return (text:gsub("<!%-%-.-%-%->", ""))
end

local function readAttributes(text)
	local attributes = {}
	for name, value in text:gmatch('([%w_]+)%s*=%s*"([^"]*)"') do
		attributes[name] = value
	end
	return attributes
end

-- The monsters of a raid and how long it takes, or nil when these tests cannot use it.
local function readRaid(path)
	local raid = { spawns = {}, time = 0, announces = false }
	for element, text in readFile(path):gmatch("<(%a+)%s+(delay=[^>]*)>") do
		local step = readAttributes(text)
		if element == "announce" then
			raid.announces = true
		elseif element == "singlespawn" then
			raid.spawns[#raid.spawns + 1] = { name = step.name, position = Position(tonumber(step.x), tonumber(step.y), tonumber(step.z)) }
		else
			return nil
		end
		raid.time = math.max(raid.time, tonumber(step.delay))
	end
	return #raid.spawns > 0 and raid.time <= longestDelay and raid or nil
end

local function findRaid(t)
	if configManager.getBoolean(configKeys.DISABLE_LEGACY_RAIDS) then
		t:skip("disableLegacyRaids is on in this server")
	end
	local sendsWebhook = configManager.getString(configKeys.DISCORD_WEBHOOK_URL) ~= ""
	local folder = DATA_DIRECTORY .. "/raids/"
	local best
	for text in readFile(folder .. "raids.xml"):gmatch("<raid%s+([^>]*)>") do
		local attributes = readAttributes(text)
		local raid = attributes.file and readRaid(folder .. attributes.file)
		-- An announcement also goes to the Discord of the server.
		if raid and not (raid.announces and sendsWebhook) and (not best or raid.time < best.time) then
			raid.name = attributes.name
			best = raid
		end
	end
	if not best then
		t:skip("the data pack has no raid that is fast and simple enough")
	end
	return best
end

local function findMonsters(raid)
	local found = {}
	for _, spawn in ipairs(raid.spawns) do
		for _, creature in ipairs(Game.getSpectators(spawn.position, false, false, 5, 5, 5, 5)) do
			if creature:isMonster() and creature:getName():lower() == spawn.name:lower() then
				found[creature:getId()] = creature
			end
		end
	end
	return found
end

-- How many monsters of the raid were not there before.
local function countNew(raid, before)
	local count = 0
	for id in pairs(findMonsters(raid)) do
		if not before[id] then
			count = count + 1
		end
	end
	return count
end

-- Gives a raid that is not running. When the test ends, nothing of it stays.
local function prepareRaid(t)
	local raid = findRaid(t)
	local before = findMonsters(raid)
	t:cleanup(function()
		Game.reload(RELOAD_TYPE_RAIDS)
		for id, monster in pairs(findMonsters(raid)) do
			if not before[id] then
				monster:remove()
			end
		end
	end)
	return raid, before
end

local function start(t, raid)
	local result = Game.startRaid(raid.name)
	if result == RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING then
		t:skip("the server is running another raid")
	end
	t:equal(result, RETURNVALUE_NOERROR, raid.name)
end

SelfTest.suite("raids", { description = "raids of the XML files, started by name", exclusive = true }, function(suite)
	suite:test("a raid that does not exist does not start", function(t)
		t:equal(Game.startRaid("a raid of nobody"), RETURNVALUE_NOSUCHRAIDEXISTS)
		t:equal(Game.startRaid(""), RETURNVALUE_NOSUCHRAIDEXISTS)
	end)

	suite:test("a raid creates its monsters, and can run again", { timeout = 60000 }, function(t)
		local raid, before = prepareRaid(t)
		for run = 1, 2 do
			start(t, raid)
			t:equal(countNew(raid, before), #raid.spawns * (run - 1), "nothing appears at once")
			t:waitUntil("the monsters appear", raid.time + 10000, function()
				return countNew(raid, before) == #raid.spawns * run
			end)
			-- The last step can be an announcement.
			t:sleep(raid.time + 1500)
		end
	end)

	suite:test("the case of the name does not matter", function(t)
		local raid = prepareRaid(t)
		raid.name = raid.name:upper()
		start(t, raid)
	end)

	suite:test("two raids do not run at the same time", function(t)
		local raid = prepareRaid(t)
		start(t, raid)
		t:equal(Game.startRaid(raid.name), RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING)
		t:equal(Game.startRaid("a raid of nobody"), RETURNVALUE_NOSUCHRAIDEXISTS, "the name comes first")
	end)

	suite:test("a reload stops the raid, and its name can start again", function(t)
		local raid, before = prepareRaid(t)
		start(t, raid)
		t:equal(Game.reload(RELOAD_TYPE_RAIDS), true)
		t:sleep(raid.time + 2500)
		t:equal(countNew(raid, before), 0, "no monster appears")
		t:equal(Game.startRaid(raid.name), RETURNVALUE_NOERROR)
	end)
end)
