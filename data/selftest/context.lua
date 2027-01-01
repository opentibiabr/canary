-- What a test receives as "t": checks, waits, cleanups and subjects.

local Context = {}
Context.__index = Context
SelfTest.Context = Context

-- Failures

-- The line of the suite that is running, such as "conditions.lua:42".
local function currentLine()
	for level = 2, 30 do
		local info = debug.getinfo(level, "Sl")
		if not info then
			return nil
		end
		local file = info.source:match("selftest[/\\]suites[/\\]([^/\\]+)$")
		if file and info.currentline > 0 then
			return string.format("%s:%d", file, info.currentline)
		end
	end
end

local function describe(value)
	if type(value) == "string" then
		return string.format("'%s'", value)
	end
	return tostring(value)
end

-- Every problem of a test is a table with the message, with "isSkip" when the test cannot run here, and with "needsClient" when the
-- reason is that nobody plays.
local function raise(message, explanation)
	if explanation then
		message = explanation .. ": " .. message
	end
	local line = currentLine()
	error({ isSelfTest = true, message = line and (line .. ": " .. message) or message })
end

-- Turns any error into this table, still in the place where it happened.
function SelfTest.toFailure(problem)
	if type(problem) == "table" and problem.isSelfTest then
		return problem
	end
	local message = tostring(problem)
	local line = currentLine()
	if line and not message:find(line, 1, true) then
		message = line .. ": " .. message
	end
	return { isSelfTest = true, message = "script error: " .. message }
end

-- Life

-- "playerId" is the player who asked for the tests, if there is one. "announce" tells the report which line the server is going to
-- write in the log.
function SelfTest.newContext(playerId, announce)
	return setmetatable({ playerId = playerId, announce = announce, cleanups = {} }, Context)
end

function Context:enter()
	self.thread = coroutine.running()
end

-- Runs all the cleanups, the last one first. Returns the first problem, if there is one.
function Context:close()
	local firstProblem
	for index = #self.cleanups, 1, -1 do
		local done, problem = pcall(self.cleanups[index])
		if not done and not firstProblem then
			firstProblem = "the cleanup failed: " .. (type(problem) == "table" and problem.message or tostring(problem))
		end
	end
	self.cleanups = {}
	return firstProblem
end

-- Runs the function when the test ends, also when it fails or when its time ends. It cannot sleep.
function Context:cleanup(action)
	self.cleanups[#self.cleanups + 1] = action
end

-- Checks. The last argument is always an optional explanation, which comes before the values in the report.

function Context:fail(message)
	raise(message)
end

-- Ends the test without a result, when this server cannot run it. In the CI this is a problem.
function Context:skip(reason)
	error({ isSelfTest = true, isSkip = true, message = reason })
end

function Context:equal(actual, expected, explanation)
	if actual ~= expected then
		raise(string.format("expected %s, got %s", describe(expected), describe(actual)), explanation)
	end
end

function Context:notEqual(actual, unwanted, explanation)
	if actual == unwanted then
		raise(string.format("expected another value than %s", describe(unwanted)), explanation)
	end
end

-- The result of 0 / 0 is not equal to itself, and it fails.
function Context:near(actual, expected, tolerance, explanation)
	local isNumber = type(actual) == "number" and actual == actual
	if not isNumber or math.abs(actual - expected) > tolerance then
		raise(string.format("expected %s, %s more or less, got %s", expected, tolerance, describe(actual)), explanation)
	end
end

function Context:truthy(value, explanation)
	if not value then
		raise(string.format("expected a true value, got %s", describe(value)), explanation)
	end
end

function Context:falsy(value, explanation)
	if value then
		raise(string.format("expected false or nil, got %s", describe(value)), explanation)
	end
end

-- Looks for a value in a list, or for a part of a text.
function Context:contains(container, value, explanation)
	if type(container) == "string" then
		if not container:find(value, 1, true) then
			raise(string.format("expected %s inside %s", describe(value), describe(container)), explanation)
		end
		return
	end
	local values = {}
	for _, entry in ipairs(container) do
		if entry == value then
			return
		end
		values[#values + 1] = describe(entry)
	end
	raise(string.format("expected %s in the list {%s}", describe(value), table.concat(values, ", ")), explanation)
end

-- The function must raise an error, and its message must have this text.
function Context:raises(action, text, explanation)
	local done, problem = pcall(action)
	if done then
		raise("expected an error", explanation)
	end
	if text then
		local message = type(problem) == "table" and problem.message or tostring(problem)
		self:contains(message, text, explanation)
	end
end

-- Time

-- Lets the server work for this time. Only the test can call it, not a function that the server calls.
function Context:sleep(milliseconds)
	if coroutine.running() ~= self.thread then
		raise("only the body of the test can sleep")
	end
	coroutine.yield("sleep", milliseconds)
	self:checkCallbacks()
end

-- Sleeps until the function returns a true value, and returns that value. Fails when it takes longer than the limit.
function Context:waitUntil(description, limit, condition)
	local deadline = SelfTest.clock() + limit
	while true do
		local value = condition()
		if value then
			return value
		end
		if SelfTest.clock() >= deadline then
			raise(string.format("waited %d ms until %s", limit, description))
		end
		self:sleep(100)
	end
end

-- Functions of the server

local function unwrap(done, ...)
	if not done then
		error((...), 0)
	end
	return ...
end

-- Runs the function out of the coroutine of the test, and returns what it returns. The server needs this to register events:
-- "event.onDeath = ..." and "event:register()" fail inside a coroutine. The function cannot sleep.
function Context:main(action)
	if coroutine.running() ~= self.thread then
		return action()
	end
	return unwrap(coroutine.yield("call", action))
end

-- Wraps a function that the server is going to call, such as one of an event. A check that fails inside of it fails the test,
-- and not the server.
function Context:callback(action)
	local function collect(...)
		return { n = select("#", ...), ... }
	end
	return function(...)
		local results = collect(xpcall(action, SelfTest.toFailure, ...))
		if results[1] then
			return unpack(results, 2, results.n)
		end
		self.callbackFailure = self.callbackFailure or results[2]
	end
end

function Context:checkCallbacks()
	if self.callbackFailure then
		error(self.callbackFailure)
	end
end

-- Says that this test makes the server write a warning or an error with this text, once. The CI fails with any other warning,
-- and also when this one does not appear.
function Context:expectLog(text)
	self.announce(text)
end

-- Files of the server

-- The text of an XML file without its comments, or nil when it cannot be read.
function SelfTest.readXml(path)
	local file = io.open(path, "r")
	if not file then
		return nil
	end
	local text = file:read("*a")
	file:close()
	return (text:gsub("<!%-%-.-%-%->", ""))
end

-- The level that a script of data/scripts/weapons asks for. It comes from the file, and not from the item that the script changes.
function SelfTest.levelOfWeaponScript(name)
	local path = CORE_DIRECTORY .. "/scripts/weapons/scripts/" .. name:gsub(" ", "_") .. ".lua"
	local text = assert(SelfTest.readXml(path), "cannot read " .. path)
	return tonumber(text:match(":level%((%d+)%)") or 0)
end

-- Goes over the elements of an XML text that have attributes, in their order. Gives the name of each one, in small letters, and its
-- attributes, by name.
function SelfTest.eachElement(text)
	local nextElement = text:gmatch("<(%a+)%s+([^>]*)>")
	return function()
		local element, attributesText = nextElement()
		if not element then
			return nil
		end
		local attributes = {}
		for name, _, value in attributesText:gmatch("([%w_]+)%s*=%s*([\"'])(.-)%2") do
			attributes[name] = value
		end
		return element:lower(), attributes
	end
end

-- Subjects

-- Monsters that do nothing: they do not walk, attack or defend themselves, and they have no immunity. The monsters of a server do
-- not hurt each other, so the fighter belongs to a faction that has the others as enemies. They are "undead" to leave no blood.
local dummyName = "Self Test Dummy"
local fighterName = "Self Test Fighter"
local bossName = "Self Test Boss"
local corpseId = 5964 -- a dead rat, which goes away in seconds
-- How many places the search wants, and how far from the temple it goes.
local wantedPlaces = 96
local searchRadius = 100
local places = nil

local function registerDummy(name, faction, enemyFactions, isRewardBoss)
	-- It fails when the type exists, and MonsterType(name) writes an error in the log when it does not. A reload of the monsters
	-- removes it, so each creation tries again.
	local isNew, monsterType = pcall(Game.createMonsterType, name)
	if not isNew then
		return
	end
	monsterType:register({
		description = "a self test monster",
		experience = 0,
		outfit = { lookType = 128 },
		health = 1000,
		maxHealth = 1000,
		race = "undead",
		corpse = corpseId,
		speed = 100,
		faction = faction,
		enemyFactions = enemyFactions,
		changeTarget = { interval = 1000, chance = 0 },
		flags = {
			summonable = false,
			attackable = true,
			hostile = false,
			rewardBoss = isRewardBoss,
			convinceable = false,
			pushable = false,
			illusionable = false,
			canPushItems = false,
			canPushCreatures = false,
			staticAttackChance = 100,
			targetDistance = 1,
			runHealth = 0,
		},
		defenses = { defense = 0, armor = 0, mitigation = 0 },
		attacks = {},
		loot = {},
	})
end

local function isFree(tile)
	return tile:isWalkable(true, true, true, true) and not tile:getHouse() and not tile:hasFlag(TILESTATE_TELEPORT) and not tile:hasFlag(TILESTATE_MAGICFIELD)
end

-- Free tiles out of the protection zone, from the temple outwards. One tile between two of them stays empty.
local function findPlaces(temple)
	local found = {}
	local function try(x, y)
		local position = Position(temple.x + x, temple.y + y, temple.z)
		local tile = Tile(position)
		if tile and isFree(tile) then
			found[#found + 1] = position
		end
		return #found == wantedPlaces
	end

	for radius = 2, searchRadius, 2 do
		for offset = -radius, radius, 2 do
			if try(offset, -radius) or try(offset, radius) then
				return found
			end
			if math.abs(offset) < radius and (try(-radius, offset) or try(radius, offset)) then
				return found
			end
		end
	end
	return found
end

-- A free tile next to a position, other than `except`.
function Context:tileNextTo(center, except)
	for x = -1, 1 do
		for y = -1, 1 do
			local position = Position(center.x + x, center.y + y, center.z)
			local tile = Tile(position)
			if position ~= center and position ~= except and tile and isFree(tile) then
				return position
			end
		end
	end
	error("There is no free tile next to this position.", 2)
end

-- A free place of the map that no other test uses until this one ends.
function Context:place()
	if not places then
		places = {}
		for _, town in ipairs(Game.getTowns()) do
			local found = findPlaces(town:getTemplePosition())
			if #found > #places then
				places = found
			end
			if #places == wantedPlaces then
				break
			end
		end
	end

	-- The first of the list is the one that nobody used for the longest time.
	for index, position in ipairs(places) do
		if not Tile(position):getTopCreature() then
			table.remove(places, index)
			self:cleanup(function()
				places[#places + 1] = position
			end)
			return position
		end
	end
	self:skip("the map has no free place near a temple")
end

-- Removes in the end the corpse that a monster of the test leaves in this position. It is called before the monster dies.
function Context:removeCorpseLater(position, corpseId)
	local otherItems = Tile(position):getItems() or {}
	self:cleanup(function()
		-- What was there before is not of the test. What came after its corpse is not either, and the newest item is the first one.
		local ownCorpse
		for _, item in ipairs(Tile(position):getItems() or {}) do
			if item:getId() == corpseId and not table.contains(otherItems, item) then
				ownCorpse = item
			end
		end
		if ownCorpse then
			ownCorpse:remove()
		end
	end)
end

-- Creates a monster, which leaves the map when the test ends. The default is a dummy with 1000 of health.
-- Options: "name", for another monster, which keeps its own health, "fighter", for a dummy that can hurt the others, "boss", for a
-- dummy with a reward chest, "health" and "position".
function Context:monster(options)
	options = options or {}
	registerDummy(dummyName)
	registerDummy(fighterName, FACTION_LION, { FACTION_DEFAULT })
	if options.boss then
		-- The type of a boss has a function that runs when it appears, and the server does not take one from a coroutine.
		self:main(function()
			registerDummy(bossName, nil, nil, true)
		end)
	end
	local name = options.name or (options.boss and bossName) or (options.fighter and fighterName or dummyName)
	local position = options.position or self:place()
	local monster = Game.createMonster(name, position, false, true)
	if not monster then
		raise(string.format("the monster '%s' could not be created", name))
	end
	self:removeCorpseLater(position, monster:getType():corpseId())
	self:cleanup(function()
		if not monster:isRemoved() then
			monster:remove()
		end
	end)
	monster:setMoveLocked(true)
	-- The rates of the server multiply the health of the type.
	local health = options.health or (not options.name and 1000)
	if health then
		monster:setMaxHealth(health)
		monster:setHealth(health)
	end
	return monster
end

-- Fire damage at once. "attacker" is a fighter, or nil for damage without an owner.
-- The server multiplies the damage of a fighter by its rate and cuts the decimals, so this divides it before. The result is never less
-- than what the test wants, and with an unusual rate it can be a little more. Returns the damage that arrives, with its decimals.
function Context:hurt(target, damage, attacker)
	local rate = attacker and configManager.getFloat(configKeys.RATE_MONSTER_ATTACK, false) or 1
	if rate <= 0 then
		self:skip("the monsters of this server hurt nobody, because rateMonsterAttack is 0")
	end
	damage = math.ceil(damage / rate)
	doTargetCombatHealth(attacker or 0, target, COMBAT_FIREDAMAGE, -damage, -damage, CONST_ME_NONE)
	return damage * rate
end

-- A death is not immediate: the server ends what it is doing and then removes the monster.
function Context:waitForDeath(monster)
	self:waitUntil("the monster dies", 15000, function()
		return monster:isRemoved()
	end)
end

-- The characters that schema.sql creates.
local sampleNames = { "Knight Sample", "Paladin Sample", "Sorcerer Sample", "Druid Sample", "Monk Sample" }

-- Loads one of the sample characters. Each call gives another copy, and what a test changes in it is not saved. To load a character
-- writes in the database only what a login also creates: the date of its account and its line of the charms. It is not on the map, so
-- its conditions start and end but time does not pass for them, and Player(id) does not find it.
-- Do not hurt it, because the combat needs the tile of the target. Do not change what the server keeps out of the character, such
-- as its kv, its guild or its house.
function Context:player()
	for _, name in ipairs(sampleNames) do
		if not Player(name) then
			local result = db.storeQuery("SELECT `id` FROM `players` WHERE `name` = " .. db.escapeString(name))
			if result then
				Result.free(result)
				return Game.getOfflinePlayer(name)
			end
		end
	end
	self:skip("the database has no sample character that is offline")
end

-- The player who asked for the tests, for what needs a client. Without one, as in the CI, the test is skipped. It is the only skip
-- that the CI accepts.
-- It is the character of a person: a cleanup must restore everything that the test changes.
function Context:caller()
	local player = self.playerId and Player(self.playerId)
	if not player then
		error({ isSelfTest = true, isSkip = true, needsClient = true, message = "a player must run it with /selftest" })
	end
	return player
end
