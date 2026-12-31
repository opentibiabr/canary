-- Guild war kill and score regression tests.
-- Run from the repository root: luajit tests/lua/test_guild_war_kills.lua
-- An optional argument runs the same tests against another copy of death.lua.

local scriptPath = arg and arg[1] or "data/scripts/creaturescripts/player/death.lua"

local passed, failed, errors = 0, 0, {}

local function assertEqual(actual, expected, message)
	if actual ~= expected then
		error(string.format("%s: expected %s, got %s", message or "value", tostring(expected), tostring(actual)), 2)
	end
end

-- Database fake with only the statements of the death script.
local wars, kills, deaths, pending, broadcasts, nextResult, results, refreshes

local function unquote(literal)
	return (literal:gsub("\\(.)", "%1"))
end

-- Reads a quoted SQL string that starts at the given position.
local function readString(sql, position)
	if sql:sub(position, position) ~= "'" then
		return nil
	end

	local index = position + 1
	while index <= #sql do
		local char = sql:sub(index, index)
		if char == "\\" then
			index = index + 2
		elseif char == "'" then
			return unquote(sql:sub(position + 1, index - 1)), index + 1
		else
			index = index + 1
		end
	end
	return nil
end

local function insertKill(sql)
	local position = select(2, sql:find("VALUES (", 1, true))
	if not position then
		return false
	end

	local killer, afterKiller = readString(sql, position + 1)
	if not killer or sql:sub(afterKiller, afterKiller + 1) ~= ", " then
		return false
	end

	local target, afterTarget = readString(sql, afterKiller + 2)
	if not target then
		return false
	end

	local killerGuild, targetGuild, time, warId = sql:sub(afterTarget):match("^, (%d+), (%d+), (%d+), (%d+)%)$")
	if not killerGuild then
		return false
	end

	kills[#kills + 1] = { killer = killer, target = target, killerGuild = tonumber(killerGuild), targetGuild = tonumber(targetGuild), time = tonumber(time), warId = tonumber(warId) }
	return true
end

local function runQuery(sql)
	if sql:find("INSERT INTO `player_deaths`", 1, true) then
		deaths = deaths + 1
		return true
	end

	if sql:find("INSERT INTO `guildwar_kills`", 1, true) then
		return insertKill(sql)
	end

	local endedAt, warId = sql:match("^UPDATE `guild_wars` SET `status` = 4, `ended` = (%d+) WHERE `status` = 1 AND `id` = (%d+)$")
	if warId then
		local war = wars[tonumber(warId)]
		if war and war.status == 1 then
			war.status, war.ended = 4, tonumber(endedAt)
		end
		return true
	end

	error("unexpected query: " .. sql)
end

local function newResult(row)
	nextResult = nextResult + 1
	results[nextResult] = row
	return nextResult
end

local function countKills(warId, guildId)
	local count = 0
	for _, kill in ipairs(kills) do
		if kill.warId == warId and kill.killerGuild == guildId then
			count = count + 1
		end
	end
	return count
end

db = {
	escapeString = function(value)
		return "'" .. value:gsub("[\\'\"]", "\\%0") .. "'"
	end,
	query = runQuery,
	asyncQuery = function(sql)
		pending[#pending + 1] = sql
	end,
	storeQuery = function(sql)
		if sql:find("FROM `player_deaths`", 1, true) then
			return deaths > 0 and newResult({}) or false
		end

		if sql:find("guild1_kills", 1, true) then
			local first, second, warId = sql:match("%(`guild1` = (%d+) OR `guild2` = (%d+)%) AND `status` = 1 AND `id` = (%d+)$")
			local war = wars[tonumber(warId)]
			if not war or war.status ~= 1 or (war.guild1 ~= tonumber(first) and war.guild2 ~= tonumber(second)) then
				return false
			end
			return newResult({ guild1 = war.guild1, frags_limit = war.fragsLimit, guild1_kills = countKills(war.id, war.guild1), guild2_kills = countKills(war.id, war.guild2) })
		end

		local a, b, c, d = sql:match("`status` = 1 AND %(%(`guild1` = (%d+) AND `guild2` = (%d+)%) OR %(`guild1` = (%d+) AND `guild2` = (%d+)%)%)$")
		assert(a, "unexpected query: " .. sql)
		for _, war in pairs(wars) do
			if war.status == 1 and ((war.guild1 == tonumber(a) and war.guild2 == tonumber(b)) or (war.guild1 == tonumber(c) and war.guild2 == tonumber(d))) then
				return newResult({ id = war.id })
			end
		end
		return false
	end,
}

Result = {
	getNumber = function(resultId, column)
		return results[resultId][column]
	end,
	free = function(resultId)
		results[resultId] = nil
	end,
}

-- Game fakes.
TALKTYPE_CHANNEL_R1 = 14
SCREENSHOT_TYPE_DEATHPVP = 1
SCREENSHOT_TYPE_DEATHPVE = 2
SCREENSHOT_TYPE_PLAYERKILL = 3
announcementChannels = {}
Webhook = { sendMessage = function() end }
Game = {
	broadcastMessage = function(text)
		broadcasts[#broadcasts + 1] = text
	end,
}

local playersById, inWar

-- The players read the state of the war again, so the refresh must come after the update of the war.
function Game.refreshGuildWars()
	refreshes = refreshes + 1
	inWar = wars[7].status == 1
	return true
end

function isInWar(playerId, targetId)
	assert(playersById[playerId] and playersById[targetId], "isInWar needs two players")
	return inWar
end

local function newGuild(id, name)
	local guild = { members = {} }
	function guild:getId()
		return id
	end
	function guild:getName()
		return name
	end
	function guild:getMembersOnline()
		return self.members
	end
	return guild
end

local nextCreatureId = 0

local function newPlayer(name, guild)
	nextCreatureId = nextCreatureId + 1
	local id = nextCreatureId
	local player = { messages = {} }
	function player:getId()
		return id
	end
	function player:getGuid()
		return id
	end
	function player:getName()
		return name
	end
	function player:getGuild()
		return guild
	end
	function player:getLevel()
		return 100
	end
	function player:getKillers()
		return {}
	end
	function player:getMarkdownLink()
		return name
	end
	function player:isPlayer()
		return true
	end
	function player:isMonster()
		return false
	end
	function player:getMaster()
		return nil
	end
	function player:takeScreenshot() end
	function player:sendChannelMessage(_, text, talkType, channelId)
		self.messages[#self.messages + 1] = { text = text, talkType = talkType, channelId = channelId }
	end

	playersById[id] = player
	if guild then
		guild.members[#guild.members + 1] = player
	end
	return player
end

local function newMonster(name, master)
	local monster = {}
	function monster:isPlayer()
		return false
	end
	function monster:isMonster()
		return true
	end
	function monster:getMaster()
		return master
	end
	function monster:getName()
		return name
	end
	function monster:getType()
		return {
			getNameDescription = function()
				return "a " .. name
			end,
		}
	end
	return monster
end

local onDeath
function CreatureEvent()
	return {
		register = function(self)
			onDeath = self.onDeath
		end,
	}
end

assert(loadfile(scriptPath))()

-- One active war between the guild "Red" (guild1) and the guild "Blue" (guild2).
local function newWorld(fragsLimit)
	wars = { [7] = { id = 7, guild1 = 1, guild2 = 2, status = 1, fragsLimit = fragsLimit or 10 } }
	kills, deaths, pending, broadcasts, nextResult, results = {}, 0, {}, {}, 0, {}
	playersById, inWar, refreshes = {}, true, 0

	local red, blue = newGuild(1, "Red"), newGuild(2, "Blue")
	return {
		red = red,
		blue = blue,
		redPlayer = newPlayer("Kal'Dor", red),
		bluePlayer = newPlayer("Ann O'Neil", blue),
	}
end

local function die(victim, killer)
	onDeath(victim, nil, killer, killer, false, false)
	for _, sql in ipairs(pending) do
		runQuery(sql)
	end
	pending = {}
end

local function assertNoWarEffect(world)
	assertEqual(#kills, 0, "kills")
	assertEqual(#world.redPlayer.messages, 0, "red messages")
	assertEqual(#world.bluePlayer.messages, 0, "blue messages")
	assertEqual(#broadcasts, 0, "broadcasts")
	assertEqual(wars[7].status, 1, "war status")
end

local function test(name, callback)
	local ok, err = pcall(callback)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		errors[#errors + 1] = { name = name, err = err }
	end
end

test("a kill is stored with the names and guilds of the war", function()
	local world = newWorld()
	die(world.redPlayer, world.bluePlayer)

	assertEqual(deaths, 1, "death records")
	assertEqual(#kills, 1, "kills")
	assertEqual(kills[1].killer, "Ann O'Neil", "killer")
	assertEqual(kills[1].target, "Kal'Dor", "target")
	assertEqual(kills[1].killerGuild, 2, "killer guild")
	assertEqual(kills[1].targetGuild, 1, "target guild")
	assertEqual(kills[1].warId, 7, "war")
	assert(kills[1].time > 0, "time")
end)

test("both guilds receive the score with the last kill counted", function()
	local world = newWorld()
	die(world.redPlayer, world.bluePlayer)

	local expected = "Kal'Dor was killed by Ann O'Neil. The new score is: Red 0:1 Blue (frags limit: 10)"
	for _, member in ipairs({ world.redPlayer, world.bluePlayer }) do
		assertEqual(#member.messages, 1, "messages")
		assertEqual(member.messages[1].text, expected, "text")
		assertEqual(member.messages[1].talkType, TALKTYPE_CHANNEL_R1, "talk type")
	end
end)

test("the score shows each guild with its own kills, for both guilds of the war", function()
	local world = newWorld()
	die(world.bluePlayer, world.redPlayer)

	assertEqual(#kills, 1, "kills")
	assertEqual(kills[1].killerGuild, 1, "killer guild")
	for _, member in ipairs({ world.redPlayer, world.bluePlayer }) do
		assertEqual(#member.messages, 1, "messages")
		assertEqual(member.messages[1].text, "Ann O'Neil was killed by Kal'Dor. The new score is: Blue 0:1 Red (frags limit: 10)", "text")
	end
end)

for _, side in ipairs({ "first", "second" }) do
	test("the war ends at the limit of the " .. side .. " guild, not before", function()
		local world = newWorld(2)
		local killer, victim = world.redPlayer, world.bluePlayer
		if side == "second" then
			killer, victim = victim, killer
		end

		die(victim, killer)
		assertEqual(wars[7].status, 1, "status after one kill")
		assertEqual(#broadcasts, 0, "broadcasts after one kill")
		assertEqual(refreshes, 0, "refreshes after one kill")

		die(victim, killer)
		assertEqual(wars[7].status, 4, "status at the limit")
		assert(wars[7].ended > 0, "end time")
		assertEqual(#broadcasts, 1, "broadcasts at the limit")
		assertEqual(broadcasts[1], string.format("%s has just won the war against %s.", killer:getGuild():getName(), victim:getGuild():getName()), "winner")
		assertEqual(refreshes, 1, "refreshes at the limit")
		assertEqual(inWar, false, "players at war after the refresh")

		die(victim, killer)
		assertEqual(#kills, 2, "kills after the end")
		assertEqual(refreshes, 1, "refreshes after the end")
	end)
end

test("a war without a limit does not end by kills", function()
	local world = newWorld(0)
	die(world.redPlayer, world.bluePlayer)
	die(world.bluePlayer, world.redPlayer)

	assertEqual(#kills, 2, "kills")
	assertEqual(#world.redPlayer.messages, 2, "messages")
	assertEqual(wars[7].status, 1, "status")
	assertEqual(#broadcasts, 0, "broadcasts")
	assertEqual(refreshes, 0, "refreshes")
end)

test("a summon kill counts for its master", function()
	local world = newWorld()
	die(world.redPlayer, newMonster("demon", world.bluePlayer))

	assertEqual(#kills, 1, "kills")
	assertEqual(kills[1].killer, "Ann O'Neil", "killer")
	assertEqual(#world.redPlayer.messages, 1, "messages")
end)

test("nothing happens without an active war", function()
	for _, status in ipairs({ 0, 4 }) do
		local world = newWorld()
		wars[7].status = status
		die(world.redPlayer, world.bluePlayer)
		assertEqual(#kills, 0, "kills")
		assertEqual(#world.redPlayer.messages, 0, "messages")
		assertEqual(#broadcasts, 0, "broadcasts")
	end
end)

test("nothing happens when the players were not loaded at war", function()
	local world = newWorld()
	inWar = false
	die(world.redPlayer, world.bluePlayer)
	assertNoWarEffect(world)
end)

test("nothing happens inside the same guild", function()
	local world = newWorld()
	die(world.redPlayer, newPlayer("Second Red", world.red))
	assertNoWarEffect(world)
end)

test("nothing happens for a monster, a field or a player without guild", function()
	local world = newWorld()
	die(world.redPlayer, newMonster("demon"))
	die(world.redPlayer, nil)
	die(world.redPlayer, newPlayer("Loner"))
	assertNoWarEffect(world)
	assertEqual(deaths, 3, "death records")
end)

print(string.format("Guild war kills: %d passed, %d failed", passed, failed))
for _, failure in ipairs(errors) do
	print(string.format("FAIL %s: %s", failure.name, failure.err))
end

os.exit(failed == 0 and 0 or 1)
