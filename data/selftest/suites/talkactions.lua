-- The talkactions of the scripts, and what their registration refuses.
--
-- Only a client can say a text, so the unit tests cover how the server finds the talkaction of a text and calls it. A talkaction cannot
-- be removed without a reload, so no test here registers a new one.

-- Runs the file of a talkaction here, without registering it, and returns its functions by the first word.
local function loadScript(path)
	local functions = {}
	local function newTalkAction(word)
		local ignore = function() end
		return setmetatable({}, {
			__index = function()
				return ignore
			end,
			__newindex = function(_, key, value)
				if key == "onSay" then
					functions[word] = value
				end
			end,
		})
	end
	setfenv(assert(loadfile(CORE_DIRECTORY .. "/scripts/talkactions/" .. path)), setmetatable({ TalkAction = newTalkAction }, { __index = _G }))()
	return functions
end

SelfTest.suite("talkactions", { description = "the talkactions of the scripts and what a registration refuses" }, function(suite)
	suite:test("the talkactions of the scripts are there", function(t)
		local all = Game.getTalkActions()
		for name, talkAction in pairs(all) do
			t:equal(talkAction:getName(), name)
			local group = talkAction:getGroupType()
			t:truthy(group >= GROUP_TYPE_NORMAL and group <= GROUP_TYPE_GOD, name .. " has the group " .. group)
		end
		for name, group in pairs({ ["!commands"] = GROUP_TYPE_NORMAL, ["!bless"] = GROUP_TYPE_NORMAL, ["/pos, !pos"] = GROUP_TYPE_GAMEMASTER, ["/reload"] = GROUP_TYPE_GOD }) do
			t:truthy(all[name], name)
			t:equal(all[name]:getGroupType(), group, name)
		end
	end)

	suite:test("a talkaction without a function, without a group or with a used name is refused", function(t)
		t:expectLog("[TalkAction::bindFunction] Failed to load event")
		t:expectLog("TalkAction with name !selftest does't have groupType")
		t:main(function()
			local function create(name)
				local talkAction = TalkAction(name)
				talkAction.onSay = function()
					return true
				end
				return talkAction
			end

			local empty = TalkAction("!selftest")
			empty:groupType("normal")
			t:equal(empty:register(), false, "without a function")
			empty.onSay = nil
			t:equal(empty:register(), false, "with a function that does not exist")

			t:equal(create("!selftest"):register(), false, "without a group")

			local used = create("!commands")
			used:groupType("normal")
			t:equal(used:register(), false, "with the name of another one")
		end)
		t:equal(Game.getTalkActions()["!selftest"], nil)
	end)

	suite:test("!commands shows what the group of the player can use", function(t)
		local commands = loadScript("player/commands.lua")["!commands"]
		local function show(groupId)
			local shown
			local player = {
				getGroup = function()
					return Group(groupId)
				end,
				showTextDialog = function(_, _, text)
					shown = text
				end,
			}
			t:equal(commands(player, "!commands", ""), true)
			return shown
		end

		local ofPlayers, ofGods = show(GROUP_TYPE_NORMAL), show(GROUP_TYPE_GOD)
		t:contains(ofPlayers, "!commands [Usage]")
		t:contains(ofPlayers, "!bless")
		t:falsy(ofPlayers:find("/reload", 1, true), "a player does not see /reload")
		t:contains(ofGods, "/reload")
		t:contains(ofGods, "/pos, !pos")
	end)
end)
