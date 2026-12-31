-- The chat channels. The rules are in docs/systems/chat-channels.md.
--
-- Only a client can open, close and talk, so most of these tests look at the channels of the file and at the rules of their scripts.
-- The ones that use a member need a player who used /selftest with a channel open, and they do not change the channels of the player.
-- The suite is on demand, because everybody reads what it writes in the channels and because it loads them again.

local folder = CORE_DIRECTORY .. "/chatchannels/"

-- The ids of chatchannels.xml.
local function readChannelIds(t)
	local text = SelfTest.readXml(folder .. "chatchannels.xml")
	t:truthy(text, "chatchannels.xml")
	local ids = {}
	for id in text:gmatch('<channel%s[^>]*id="(%d+)"') do
		ids[#ids + 1] = tonumber(id)
	end
	t:truthy(#ids > 0, "chatchannels.xml has channels")
	return ids
end

-- Runs the script of a channel here, and returns its functions. The server keeps its own copy.
local function loadScript(name)
	local functions = setmetatable({}, { __index = _G })
	setfenv(assert(loadfile(folder .. "scripts/" .. name .. ".lua")), functions)()
	return functions
end

-- A normal player who can talk everywhere.
local function newSpeaker(t)
	local player = t:player()
	player:setVocation(VOCATION.ID.KNIGHT)
	player:setLevel(100)
	return player
end

local function isMember(player, channelId)
	return player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "Self test: you are in this channel.", channelId)
end

-- The player who runs the tests and a channel of the file where this player is.
local function findMember(t)
	local caller = t:caller()
	for _, id in ipairs(readChannelIds(t)) do
		if isMember(caller, id) then
			return caller, id
		end
	end
	t:skip("open a channel of the chat, such as the World Chat, before you run it")
end

SelfTest.suite("chat", { description = "channels of the file and the rules of their scripts", onDemand = true }, function(suite)
	suite:test("every channel of the file exists", function(t)
		for _, id in ipairs(readChannelIds(t)) do
			t:equal(sendChannelMessage(id, TALKTYPE_CHANNEL_Y, "Self test of the chat channels."), true, "channel " .. id)
		end
	end)

	suite:test("a channel that does not exist has no members", function(t)
		t:equal(sendChannelMessage(65000, TALKTYPE_CHANNEL_Y, "nobody reads it"), false)
		t:equal(sendGuildChannelMessage(4000000000, TALKTYPE_CHANNEL_Y, "nobody reads it"), false)
	end)

	suite:test("who is not a member does not receive the text", function(t)
		local player = newSpeaker(t)
		for _, id in ipairs(readChannelIds(t)) do
			t:equal(isMember(player, id), false, "channel " .. id)
		end
	end)

	suite:test("a reload keeps the channels", { exclusive = true }, function(t)
		t:equal(Game.reload(RELOAD_TYPE_CHAT), true)
		for _, id in ipairs(readChannelIds(t)) do
			t:equal(sendChannelMessage(id, TALKTYPE_CHANNEL_Y, "Self test of the chat channels."), true, "channel " .. id)
		end
	end)

	-- With a client

	suite:test("to open an open channel changes nothing", function(t)
		local caller, id = findMember(t)
		caller:openChannel(id)
		t:equal(isMember(caller, id), true)
	end)

	suite:test("a reload keeps the members", { exclusive = true }, function(t)
		local caller, id = findMember(t)
		t:equal(Game.reload(RELOAD_TYPE_CHAT), true)
		t:equal(isMember(caller, id), true)
	end)

	-- Scripts

	suite:test("the channels of the tutors and of the guild leaders refuse a normal player", function(t)
		local player = newSpeaker(t)
		for _, name in ipairs({ "tutor", "guild_leaders" }) do
			t:falsy(loadScript(name).canJoin(player), name)
		end
	end)

	suite:test("the vocation decides the advertising channel", function(t)
		local player = newSpeaker(t)
		t:equal(loadScript("advertising").canJoin(player), true, "a knight")
		t:equal(loadScript("advertising-rook").canJoin(player), false, "a knight, in the channel of the beginners")
		player:setVocation(VOCATION.ID.NONE)
		t:equal(loadScript("advertising").canJoin(player), false, "without a vocation")
		t:equal(loadScript("advertising-rook").canJoin(player), true, "without a vocation, in the channel of the beginners")
	end)

	suite:test("a player of level 1 cannot talk", function(t)
		local player = newSpeaker(t)
		player:setLevel(1)
		for _, name in ipairs({ "world_chat", "help", "advertising-rook" }) do
			t:equal(loadScript(name).onSpeak(player, TALKTYPE_CHANNEL_Y, "hello"), false, name)
		end
	end)

	suite:test("a normal player always talks in yellow", function(t)
		local player = newSpeaker(t)
		for _, name in ipairs({ "world_chat", "english_chat", "help" }) do
			for _, class in ipairs({ TALKTYPE_CHANNEL_Y, TALKTYPE_CHANNEL_O, TALKTYPE_CHANNEL_R1 }) do
				t:equal(loadScript(name).onSpeak(player, class, "hello"), TALKTYPE_CHANNEL_Y, name .. ", class " .. class)
			end
		end
	end)

	suite:test("only one offer in two minutes", function(t)
		local player = newSpeaker(t)
		local advertising = loadScript("advertising")
		t:equal(advertising.onSpeak(player, TALKTYPE_CHANNEL_Y, "I sell a sword"), TALKTYPE_CHANNEL_Y)
		t:equal(advertising.onSpeak(player, TALKTYPE_CHANNEL_Y, "I sell a sword"), false)
	end)
end)
