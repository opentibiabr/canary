-- Run from the repository root: lua tests/lua/test_command_scripts.lua
-- Optional first argument: a directory with baseline copies of the scripts, under the same paths.
-- A chat command whose onSay does not return true, or raises an error, leaves its text to be said
-- in the chat. Only a text with "/" of a character with access is then not said. The scripts are production Lua; the server bindings are stubbed.

dofile("data/libs/functions/string.lua")
dofile("data/libs/functions/tables.lua")

local baseline = arg and arg[1]
local function scriptPath(path)
	if baseline then
		local file = io.open(baseline .. "/" .. path, "r")
		if file then
			file:close()
			return baseline .. "/" .. path
		end
	end
	return path
end

-- Accepts any call and returns nothing; records nothing.
local function inert(fields)
	return setmetatable(fields or {}, {
		__index = function()
			return function() end
		end,
	})
end

local function fakePosition()
	return inert({ x = 100, y = 100, z = 7 })
end
Position = fakePosition

-- A library or constructor that a case does not describe: it finds nothing.
local function library(fields)
	return setmetatable(inert(fields), {
		__index = function()
			return function() end
		end,
		__call = function() end,
	})
end

local messages, players, rolls
local function fakePlayer(name, fields)
	local player = inert(fields)
	player.getName = function()
		return name
	end
	player.getPosition = fakePosition
	player.getOutfit = function()
		return {}
	end
	player.getLevel = rawget(player, "getLevel") or function()
		return 1000
	end
	player.kv = function()
		local kv = inert()
		function kv:scoped()
			return kv
		end
		function kv:keys()
			return {}
		end
		return kv
	end
	for _, method in ipairs({ "sendTextMessage", "sendCancelMessage" }) do
		player[method] = function(_, first, second)
			table.insert(messages, second or first)
		end
	end
	return player
end

-- Loads one script in its own environment and returns it with its talk actions by first word.
local function loadScript(path, globals)
	local actions = {}
	local env = setmetatable({}, {
		__index = function(self, key)
			if _G[key] ~= nil then
				return _G[key]
			end
			local found = library()
			rawset(self, key, found)
			return found
		end,
	})
	local function registrable()
		return inert()
	end
	env.TalkAction = function(word)
		local action = inert()
		actions[word] = action
		return action
	end
	for _, name in ipairs({ "Action", "EventCallback", "CreatureEvent", "GlobalEvent", "MoveEvent", "Condition" }) do
		env[name] = registrable
	end
	env.Game = inert({
		getPlayers = function()
			return {}
		end,
		getSpectators = function()
			return {}
		end,
		getTalkActions = function()
			return {}
		end,
		getNormalizedPlayerName = function() end,
	})
	env.Player = setmetatable({}, {
		__call = function(_, name)
			return players[name]
		end,
	})
	env.logger = inert()
	env.configKeys = setmetatable({}, {
		__index = function(_, key)
			return key
		end,
	})
	env.configManager = inert({
		getNumber = function()
			return 0
		end,
		getBoolean = function()
			return true
		end,
		getString = function()
			return "missing"
		end,
		getFloat = function()
			return 1
		end,
	})
	env.DATA_DIRECTORY = "tests/lua/missing"
	for name, value in pairs(globals or {}) do
		env[name] = value
	end
	local chunk = assert(loadfile(scriptPath(path)))
	setfenv(chunk, env)
	chunk()
	return actions, env
end

-- The real parameter check shared by several commands.
do
	local env = setmetatable({ Player = {}, configKeys = {}, configManager = inert() }, { __index = _G })
	local source = assert(io.open("data/libs/functions/functions.lua", "r")):read("*a")
	local body = assert(source:match("\n(function HasValidTalkActionParams.-\nend)"))
	local chunk = assert(loadstring(body))
	setfenv(chunk, env)
	chunk()
	HasValidTalkActionParams = env.HasValidTalkActionParams
end
MESSAGE_EVENT_ADVANCE, MESSAGE_ADMINISTRATOR, MESSAGE_STATUS, MESSAGE_LOOK, MESSAGE_HEALED = 1, 2, 3, 4, 5

local passed, failed = 0, 0
local function test(name, callback)
	messages, players = {}, {}
	local ok, reason = pcall(callback)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		io.stderr:write(name .. ": " .. tostring(reason) .. "\n")
	end
end

local function say(actions, word, param, player)
	local result = actions[word].onSay(player or fakePlayer("Tester"), word, param)
	assert(result == true, word .. " '" .. param .. "' returned " .. tostring(result))
end

local function sent(text)
	for _, message in ipairs(messages) do
		if message:find(text, 1, true) then
			return true
		end
	end
	return false
end

local talkactions = "data/scripts/talkactions/"

test("livestream below the minimum level keeps the text private", function()
	local actions = loadScript(talkactions .. "player/livestream_system.lua", {
		db = inert(),
		configManager = inert({
			getNumber = function()
				return 200
			end,
			getBoolean = function()
				return false
			end,
			getFloat = function()
				return 1
			end,
		}),
	})
	say(
		actions,
		"!livestream",
		"password,secret",
		fakePlayer("Tester", {
			getLevel = function()
				return 8
			end,
		})
	)
	assert(sent("at least level 200"))
	for _, description in ipairs({ string.rep("a", 51), "bad!" }) do
		say(
			actions,
			"!livestream",
			"desc," .. description,
			fakePlayer("Tester", {
				getLevel = function()
					return 500
				end,
				getLivestreamViewers = function()
					return { names = {}, bans = {}, mutes = {}, kick = {}, password = "", description = "", broadcast = false }
				end,
			})
		)
	end
end)

test("position always consumes the command", function()
	local actions = loadScript(talkactions .. "gm/position.lua", {
		Tile = function() end,
	})
	say(actions, "/pos", "")
	say(actions, "/pos", "abc")
	say(actions, "/pos", "100, 100, 7", fakePlayer("Tester", { teleportTo = function() end }))
end)

test("addbosskill without a target uses the caller", function()
	local actions = loadScript(talkactions .. "god/add_bosstiary_kills.lua")
	local killed
	say(
		actions,
		"/addbosskill",
		"5,Ghazbaran",
		fakePlayer("Tester", {
			addBosstiaryKill = function(_, name, kills)
				killed = name .. kills
			end,
		})
	)
	assert(killed == "Ghazbaran5", "kills were not given to the caller")
	say(actions, "/addbosskill", "")
end)

local function loadSimraid(start)
	rolls = 0
	local raid = inert({
		kv = inert(),
		tryStart = function()
			rolls = rolls + 1
			-- far above the limit of the script: stands for a loop that never ends
			assert(rolls <= 2000000, "the simulation does not end")
			return start
		end,
	})
	return loadScript(talkactions .. "god/raids.lua", {
		Zone = function() end,
		Raid = setmetatable({ checkInterval = "1m" }, {
			__call = function()
				return raid
			end,
		}),
		ParseDuration = function(value)
			return value == "1m" and 60000 or 82800000
		end,
	})
end

test("simraid refuses missing and impossible values", function()
	local actions = loadSimraid(false)
	for _, param in ipairs({ "", ",", "1", "1,2", "a,1,1", "0,nan,1", "0,0,0", "1,1,0", "0.0001,0,1" }) do
		messages = {}
		say(actions, "/simraid", param)
		assert(#messages == 1 and rolls == 0, "'" .. param .. "' was simulated")
	end
end)

test("simraid stops at its limit of rolls", function()
	local actions = loadSimraid(false)
	say(actions, "/simraid", "0,10,0.01")
	assert(rolls == 503700 and sent("limit of 503700 rolls"))
	assert(sent("Raid never triggered in 503700 rolls") and not sent("inf"))
end)

test("simraid keeps the successful simulation", function()
	local actions = loadSimraid(true)
	say(actions, "/simraid", "0,10,0.01")
	assert(rolls == 10 and sent("Raid triggered 10 times in 10 rolls") and not sent("limit"))
end)

test("dust commands without an amount", function()
	local actions = loadScript(talkactions .. "god/forge_functions.lua")
	for word, message in pairs({ ["/adddusts"] = "Invalid dust count.", ["/removedusts"] = "Invalid dust count.", ["/setdusts"] = "Invalid dust count.", ["/adddustlevel"] = "Invalid dust level." }) do
		players.Friend = fakePlayer("Friend")
		for _, param in ipairs({ "Friend", "Friend,abc" }) do
			messages = {}
			say(actions, word, param)
			assert(sent(message))
		end
	end
end)

test("addmoney accepts only a real amount", function()
	local credited
	local actions = loadScript(talkactions .. "god/add_money.lua", {
		Bank = {
			credit = function(_, amount)
				credited = amount
				return true
			end,
		},
		Game = {
			getNormalizedPlayerName = function(name)
				return name
			end,
		},
	})
	for _, param in ipairs({ "Friend", "Friend,0", "Friend,-5", "Friend,1.5", "Friend,nan", "Friend,inf", "Friend,1e300" }) do
		messages = {}
		say(actions, "/addmoney", param)
		assert(sent("Invalid amount."), param)
	end
	assert(not credited)
	say(actions, "/addmoney", "Friend,100")
	assert(credited == 100)
	say(actions, "/addmoney", "Friend,5000000000")
	assert(credited == 5000000000)
	say(actions, "/addmoney", "Friend,10000000000000000")
	assert(credited == 1e16)
end)

test("achievement commands with an unknown achievement", function()
	local function returnArgument(value)
		return value
	end
	local actions = loadScript(talkactions .. "god/achievement_functions.lua", {
		Game = { getAchievementInfoById = returnArgument, getAchievementInfoByName = returnArgument },
	})
	players.Friend = fakePlayer("Friend")
	for word, message in pairs({ ["/addachievement"] = "Invalid achievement.", ["/removeachievement"] = "Invalid achievement identifier." }) do
		for _, param in ipairs({ "Friend,99999", "Friend,foo" }) do
			messages = {}
			say(actions, word, param)
			assert(sent(message))
		end
	end
end)

test("monster commands with bad input", function()
	local actions = loadScript(talkactions .. "god/manage_monster.lua", { CheckDustLevel = function() end })
	say(actions, "/setmonstername", "")
	assert(sent("Command param required."))
	for _, param in ipairs({ "rat,abc", "rat,3, ,abc" }) do
		messages = {}
		say(actions, "/m", param)
		assert(sent("Invalid monster count or radius."), param)
	end
end)

test("setFiendish needs a monster in front of the player", function()
	local env = setmetatable({ Player = {} }, { __index = _G })
	local source = assert(io.open(scriptPath("data/libs/functions/player.lua"), "r")):read("*a"):gsub("\r", "")
	local chunk = assert(loadstring(assert(source:match("\n(function Player:setFiendish.-\nend)"))))
	setfenv(chunk, env)
	chunk()
	local function use(tile)
		messages = {}
		env.Tile = function()
			return tile
		end
		local player = fakePlayer("Tester")
		env.Player.setFiendish(player)
		return player
	end
	local function tileWith(thing)
		return {
			getTopVisibleThing = function()
				return thing
			end,
		}
	end
	local function thing(monster)
		return {
			isMonster = function()
				return monster ~= nil
			end,
			getMonster = function()
				return monster
			end,
		}
	end
	for _, tile in ipairs({ false, tileWith(nil), tileWith(thing(nil)) }) do
		use(tile or nil)
		assert(sent("Monster not found."))
	end
	local by
	local player = use(tileWith(thing({
		setFiendish = function(_, _, who)
			by = who
		end,
	})))
	assert(by == player and #messages == 0)
end)

test("zones with a missing or unknown zone", function()
	local actions = loadScript(talkactions .. "god/zones.lua", { Zone = { getByName = function() end } })
	for _, command in ipairs({ "goto", "removeMonsters", "countMonsters", "removeNpcs", "countNpcs", "kickPlayers", "listPlayers", "countPlayers", "size" }) do
		for _, param in ipairs({ command, command .. ",unknown" }) do
			messages = {}
			say(actions, "/zones", param)
			assert(#messages == 1 and sent("Zone not found."))
		end
	end
end)

test("zones keeps a successful command", function()
	local zone = inert({
		getName = function()
			return "town"
		end,
	})
	local actions = loadScript(talkactions .. "god/zones.lua", {
		Zone = {
			getByName = function()
				return zone
			end,
		},
	})
	say(actions, "/zones", "removeNpcs,town")
	assert(sent("NPCs removed from town."))
end)

test("testlog without a message or with a wrong level", function()
	local actions = loadScript(talkactions .. "god/test.lua")
	say(actions, "/testlog", "info")
	assert(sent("Log message required."))
	say(actions, "/testlog", "loud,text")
	assert(sent("Invalid log level."))
end)

test("looktype with letters and digits", function()
	local actions = loadScript(talkactions .. "gm/looktype.lua")
	say(actions, "/looktype", "a1")
	assert(sent("Looktype must be a numerical value."))
end)

test("vip without its parameters", function()
	local actions = loadScript(talkactions .. "god/manage_vip.lua")
	for _, param in ipairs({ "", "check" }) do
		messages = {}
		say(actions, "/vip", param)
		assert(sent("Command invalid."))
	end
end)

test("countmonsters reads the file of the map and reports a missing one", function()
	local asked = {}
	local actions = loadScript(talkactions .. "gm/count_monsters.lua", {
		io = {
			open = function(path)
				table.insert(asked, path)
			end,
		},
	})
	say(actions, "/countmonsters", "")
	assert(asked[1] == "tests/lua/missing/world/missing-monster.xml", "opened " .. tostring(asked[1]))
	assert(asked[2] == "tests/lua/missing/world/otservbr-monster.xml", "opened " .. tostring(asked[2]))
	assert(#asked == 2 and sent("Monster file not found."))
end)

test("soul war commands", function()
	local loaded
	local actions = loadScript("data-otservbr-global/scripts/quests/soul_war/soul_war_mechanics.lua", {
		-- the rest of the quest is only read to register its events
		SoulWarQuest = setmetatable({
			ebbAndFlow = { mapsPath = { ebbFlow = "ebb.otbm" } },
			goshnarsGreedAccessPosition = {},
			goshnarsHatredAccessPosition = {},
			timeToCreateSearingFire = 0,
		}, {
			__index = function()
				return {}
			end,
		}),
		Game = {
			loadMap = function(path)
				loaded = path
			end,
		},
	})
	players.Friend = fakePlayer("Friend")
	for _, word in ipairs({ "/settaint", "/removetaint" }) do
		say(actions, word, "")
		say(actions, word, "Friend")
		say(actions, word, "Friend,9", fakePlayer("Tester", { getTaintNameByNumber = function() end }))
	end
	say(actions, "/changeflowmap", "ebb")
	assert(loaded == "ebb.otbm")
	say(actions, "/changeflowmap", "")
end)

test("commands that used to leave their text to be said", function()
	local friend = fakePlayer("Friend", { getHouse = function() end })
	for _, case in ipairs({
		{ "god/add_condition.lua", "/testtaintconditions", "" },
		{ "god/add_item_to_rewardchest.lua", "/addreward", "" },
		{ "god/goto_house.lua", "/gotohouse", "" },
		{ "god/goto_house.lua", "/gotohouse", "Friend" },
		{ "god/manage_kv.lua", "/getkv", "key,Nobody" },
		{ "god/manage_kv.lua", "/getallkv", "" },
		{ "god/manage_kv.lua", "/setkv", "key" },
		{ "god/manage_kv.lua", "/clearcooldown", "boss,Nobody" },
		{ "god/sound.lua", "/ambientsound", "" },
		{ "god/sound.lua", "/musicsound", "" },
		{ "god/test_send_message.lua", "/testmessage", "" },
		{ "gm/namelock.lua", "/namelock", "Nobody,reason" },
	}) do
		players.Friend = friend
		local actions = loadScript(talkactions .. case[1], {
			Game = { getOfflinePlayer = function() end },
		})
		say(actions, case[2], case[3], fakePlayer("Tester", { getHouse = function() end }))
	end

	local charms = loadScript(talkactions .. "god/charms.lua")
	players.Friend = friend
	for word, param in pairs({ ["/addcharms"] = "Friend,1", ["/addminorcharms"] = "Friend,1", ["/resetcharms"] = "Friend", ["/charmexpansion"] = "Friend", ["/charmrunes"] = "Friend" }) do
		say(charms, word, param)
	end
	say(
		loadScript(talkactions .. "god/charms.lua", {
			MonsterType = function()
				return inert({
					raceId = function()
						return 1
					end,
				})
			end,
		}),
		"/setbestiary",
		"Friend,Rat,1"
	)

	local forge = loadScript(talkactions .. "god/forge_functions.lua")
	say(
		forge,
		"/setfiendish",
		"",
		fakePlayer("Tester", {
			setFiendish = function()
				return false
			end,
		})
	)
end)

-- Every command of the folder, with the parameters most likely to be typed by mistake.
local listing = assert(io.popen("ls data/scripts/talkactions/*/*.lua"))
local files = {}
for path in listing:lines() do
	table.insert(files, path)
end
listing:close()
assert(#files > 80, "talk action scripts not found")

-- What the engine gives to a command that runs without a parameter.
local function zero()
	return 0
end
local function one()
	return 1
end
local engine = {
	CORE_DIRECTORY = "data",
	dofile = function() end,
	TOWNS_LIST = { AB_DENDRIEL = 1 },
	cleanMap = zero,
	getWorldTime = zero,
	getRateFromTable = one,
	FormatNumber = tostring,
	PrettyString = tostring,
	db = library({
		escapeString = tostring,
		storeQuery = function()
			return false
		end,
	}),
	Bank = library({ balance = zero }),
	Raid = library({ registry = {} }),
	ItemType = function()
		return inert({ getId = zero })
	end,
	Zone = library({
		getAll = function()
			return {}
		end,
	}),
	Game = library({
		getPlayers = function()
			return {}
		end,
		getSpectators = function()
			return {}
		end,
		getTalkActions = function()
			return {}
		end,
		getPlayerCount = one,
	}),
}
OnExerciseTraining = {}

local function typist()
	local town = library({
		getId = one,
		getTemplePosition = fakePosition,
	})
	return fakePlayer("Tester", {
		getTown = function()
			return town
		end,
		getGroup = function()
			return inert({ getId = one })
		end,
		getStorageValue = one,
		getItemCount = zero,
		getLivestreamViewers = function()
			return { names = {}, bans = {}, mutes = {}, kick = {}, password = "", description = "", broadcast = false }
		end,
		getSkillLevel = zero,
		getBaseMagicLevel = zero,
		openForge = function()
			return true
		end,
	})
end

-- Not run here: these call methods of data/libs that already return true, or run the server self tests.
local delegated = {
	["/hasflag"] = true,
	["/setflag"] = true,
	["/removeflag"] = true,
	["/getstorage"] = true,
	["/setstorage"] = true,
	["/selftest"] = true,
}

for _, path in ipairs(files) do
	test(path, function()
		local actions = loadScript(path, engine)
		for word, action in pairs(actions) do
			if rawget(action, "onSay") and not delegated[word] then
				for _, param in ipairs({ "", "," }) do
					say(actions, word, param, typist())
				end
			end
		end
	end)
end

print(string.format("Command scripts: %d passed, %d failed", passed, failed))
if failed > 0 then
	os.exit(1)
end
