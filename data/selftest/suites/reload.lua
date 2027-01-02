-- What must still work after /reload scripts, which reads again the scripts, the monsters, the NPCs and the items.
--
-- The reload removes the events of the tests, as the ones of any script. When a test takes the same event again it does what a
-- script does while it is read: the new function takes the place of the old one, with the same name.

-- The server does nothing else while it reads the scripts, and a debug build is slow.
local timeout = 180000

-- Loads the scripts again, and then runs the function before the server continues.
local function reload(t, afterwards)
	t:main(function()
		t:equal(Game.reload(RELOAD_TYPE_SCRIPTS), true, "the scripts are loaded without a failure")
		if afterwards then
			afterwards()
		end
	end)
end

-- The login events of the scripts that both data packs use. Without one of them the login of a player is not complete.
local loginEvents = {
	"AdventurerBlessingLogin",
	"FamiliarLogin",
	"LoginBossPlayer",
	"OfflineTraining",
	"PlayerLoginGlobal",
	"RegenerateStamina",
	"SendFirstItems",
	"TaskboardLogin",
}

SelfTest.suite("reload", { description = "events, NPCs and monsters after /reload scripts", onDemand = true, exclusive = true }, function(suite)
	local function test(name, body)
		suite:test(name, { timeout = timeout }, body)
	end

	-- This is the first one, because after another reload the rates could already be wrong.
	test("the rates of the scripts are applied once", function(t)
		local function addTries()
			local player = t:player()
			player:setVocation(VOCATION.ID.KNIGHT)
			player:setSkillLevel(SKILL_SWORD, 10)
			player:addSkillTries(SKILL_SWORD, 1)
			return player:getSkillLevel(SKILL_SWORD), player:getSkillTries(SKILL_SWORD)
		end
		local level, tries = addTries()
		if level == 10 and tries == 1 then
			t:skip("the skill rate of this server is 1, and to apply it twice changes nothing")
		end
		reload(t)
		local newLevel, newTries = addTries()
		t:equal(newLevel, level, "the level")
		t:equal(newTries, tries, "the tries")
	end)

	test("an event of a monster works again with the new script", function(t)
		local calls = {}
		local function register(text)
			return t:creatureEvent("onDeath", function()
				calls[#calls + 1] = text
				return true
			end)
		end
		local monster = t:monster()
		local name = register("old")
		monster:registerEvent(name)

		reload(t)
		t:equal(register("new"), name)
		t:hurt(monster, 1000)
		t:waitForDeath(monster)
		t:equal(table.concat(calls, " "), "new")
	end)

	test("an event that left the scripts does not stop a death", function(t)
		local monster = t:monster()
		monster:registerEvent(t:creatureEvent("onPrepareDeath", function()
			return false
		end))
		t:hurt(monster, 1000)
		t:equal(monster:getHealth(), 1000, "before the reload it stops the death")

		reload(t)
		t:hurt(monster, 1000)
		t:waitForDeath(monster)
	end)

	test("an event that left the scripts does not refuse an advance", function(t)
		-- The login, the logout and the advance ask every event of their type, by name, and stop at the first one that refuses.
		local names = {}
		for index = 1, 2 do
			names[index] = t:creatureEvent("onAdvance", function()
				return true
			end)
		end

		-- Only the last one comes back, and the one before it stays without a script.
		local calls = 0
		reload(t, function()
			local event = CreatureEvent(names[2])
			event.onAdvance = t:callback(function()
				calls = calls + 1
				return true
			end)
			event:register()
		end)
		local player = t:player()
		player:setLevel(20)
		player:addExperience(Game.getExperienceForLevel(21) - Game.getExperienceForLevel(20))
		t:equal(calls, 1)
	end)

	test("the login events are there again", function(t)
		-- A creature can only register an event that has a script. A monster never runs these ones.
		local function check(when)
			local monster = t:monster()
			for _, name in ipairs(loginEvents) do
				t:equal(monster:registerEvent(name), true, name .. ", " .. when)
			end
		end
		check("before")
		reload(t)
		check("after")
	end)

	test("the action of an item is there again", function(t)
		-- The health potion has an action in the scripts of both data packs, so the server refuses another one for it.
		local potionId = 266
		t:expectLog("Duplicate registered item with id: " .. potionId)
		t:expectLog("missing id/aid/uid/position for one script event")
		reload(t, function()
			local action = Action()
			action.onUse = function()
				return false
			end
			action:id(potionId)
			action:register()
		end)
	end)

	test("the arrows with a script ask for their level again", function(t)
		-- The level comes only from the script, and the reload reads the items again after the scripts.
		local diamondArrow, burstArrow = 35901, 3449
		local level = SelfTest.levelOfWeaponScript("diamond arrow")
		t:equal(ItemType(diamondArrow):getRequiredLevel(), level)
		reload(t)
		t:equal(ItemType(diamondArrow):getRequiredLevel(), level, "after /reload scripts")
		t:equal(ItemType(burstArrow):getWeaponType(), WEAPON_AMMO)
		t:main(function()
			t:equal(Game.reload(RELOAD_TYPE_ITEMS), true, "the items are loaded without a failure")
		end)
		t:equal(ItemType(diamondArrow):getRequiredLevel(), level, "after /reload items")
	end)

	test("the spells and the runes of the scripts are there again", function(t)
		local spell, rune = Spell("exura sio"), Spell(3155)
		local name, runeName = spell:name(), rune:name()
		reload(t)
		t:equal(Spell('exura sio "Somebody"'):name(), name)
		t:equal(Spell(3155):name(), runeName)
		-- The scripts made them again, and the ones of before are not in the server.
		t:truthy(Spell("exura sio") ~= spell)
		t:truthy(Spell(3155) ~= rune)
	end)

	test("the movement events of the scripts are there again", function(t)
		-- Two events that both data packs have: an oven bakes the dough, and only a player of this level can wear the claw.
		local oven, dough, bread, claw = 2535, 3604, 3600, 9393
		local position = t:place()
		t:cleanup(function()
			for _, item in ipairs(Tile(position):getItems() or {}) do
				if table.contains({ oven, dough, bread }, item:getId()) then
					item:remove()
				end
			end
		end)
		t:truthy(Game.createItem(oven, 1, position), "the oven is created")

		-- The owner of a server can change the level, so it comes from the file of the script.
		local file = io.open(CORE_DIRECTORY .. "/scripts/movements/claw_of_the_noxious_spawn.lua", "r")
		t:truthy(file, "the script of the claw is there")
		local level = tonumber(file:read("*a"):match(":level%((%d+)%)"))
		file:close()
		t:truthy(level, "the script of the claw has a level")

		local function check(when)
			t:truthy(Game.createItem(dough, 1, position), "the dough is created")
			local tile = Tile(position)
			t:equal(tile:getItemCountById(dough), 0, "the dough, " .. when)
			t:equal(tile:getItemCountById(bread), 1, "the bread, " .. when)
			tile:getItemById(bread):remove()
			t:equal(ItemType(claw):getRequiredLevel(), level, "the level of the claw, " .. when)
		end
		check("before")
		reload(t)
		check("after /reload scripts")
		t:main(function()
			t:equal(Game.reload(RELOAD_TYPE_ITEMS), true)
		end)
		check("after /reload items")
	end)

	test("a monster stays and a new one can be created", function(t)
		local monster = t:monster()
		reload(t)
		t:equal(monster:isRemoved(), false)
		t:hurt(monster, 10)
		t:equal(monster:getHealth(), 990)
		t:equal(t:monster({ name = "Cave Rat" }):getName(), "Cave Rat")
	end)

	test("an NPC stays and a new one can be created", function(t)
		local function create()
			local npc = Game.createNpc("Canary", t:place(), false, true)
			t:truthy(npc, "the NPC Canary is created")
			t:cleanup(function()
				npc:remove()
			end)
			return npc
		end
		local npc = create()
		reload(t)
		t:equal(npc:isRemoved(), false)
		t:equal(npc:getName(), "Canary")
		t:equal(create():getName(), "Canary")
		t:equal(npc:isMerchant(), true, "the shop is there")
	end)

	test("a global event runs once and not twice", function(t)
		local old, new = {}, {}
		local name = t:globalEvent(1000, function()
			old[#old + 1] = true
			return true
		end)
		t:waitUntil("it runs", 10000, function()
			return #old > 0
		end)

		reload(t)
		local count = #old
		t:equal(
			t:globalEvent(1000, function()
				new[#new + 1] = systemTime()
				return true
			end),
			name
		)
		-- An event that runs twice never keeps the interval.
		t:waitForPace(new, 1000)
		t:equal(#old, count, "the old one does not run")
	end)

	test("an event callback runs once and not twice", function(t)
		local monster = t:monster()
		local calls = {}
		local function register(text)
			return t:eventCallback("creatureOnChangeOutfit", function(creature)
				if creature == monster then
					calls[#calls + 1] = text
				end
				return true
			end)
		end
		local name = register("old")
		reload(t)
		monster:setOutfit({ lookType = 130 })
		t:equal(#calls, 0, "without its script")

		t:equal(register("new"), name)
		monster:setOutfit({ lookType = 131 })
		t:equal(table.concat(calls, " "), "new")
	end)

	test("the same talkactions are there again", function(t)
		local function list()
			local names = {}
			for name, talkAction in pairs(Game.getTalkActions()) do
				names[#names + 1] = name .. " " .. talkAction:getGroupType()
			end
			table.sort(names)
			return table.concat(names, "\n")
		end
		local before = list()
		t:contains(before, "!commands 1")
		reload(t)
		t:equal(list(), before)
	end)

	test("a daily event runs at its time, and false removes it", function(t)
		local calls = {}
		local expected
		-- The server looks at the next time only when it loads the events, so the event comes together with the others.
		local function register(seconds)
			local event = GlobalEvent("SelfTest daily")
			event.onTime = t:callback(function()
				calls[#calls + 1] = os.time()
				return false
			end)
			expected = os.time() + seconds
			t:equal(event:time(os.date("%H:%M:%S", expected)), true)
			return event:register()
		end

		reload(t, function()
			t:equal(register(3), true)
		end)
		-- An event that did not run waits there until tomorrow, and only a reload removes it.
		t:cleanup(function()
			reload(t)
		end)
		t:waitUntil("it runs", 15000, function()
			return #calls > 0
		end)
		t:truthy(calls[1] >= expected, "not before its time")

		t:sleep(2500)
		t:equal(#calls, 1)
		local isRegistered = t:main(function()
			return register(0)
		end)
		t:equal(isRegistered, true, "its name is free again")
	end)

	suite:test("the groups have the same flags after /reload groups", function(t)
		local function read()
			local texts = {}
			for id = 1, 6 do
				local group = Group(id)
				t:truthy(group, "the group " .. id)
				local flags = {}
				for flag = 0, IgnoredByNpcs do
					flags[#flags + 1] = group:hasFlag(flag) and "1" or "0"
				end
				texts[id] = string.format("%s %s %d %d %s", group:getName(), tostring(group:getAccess()), group:getMaxDepotItems(), group:getMaxVipEntries(), table.concat(flags))
			end
			return table.concat(texts, "\n")
		end

		t:main(function()
			local before = read()
			t:equal(Game.reload(RELOAD_TYPE_GROUPS), true)
			t:equal(read(), before)
		end)
	end)

	suite:test("the outfits, the mounts and the familiars are there after each one is loaded again", function(t)
		-- A familiar that does not need a premium account.
		local grovebeast = 993
		local player = t:player()
		player:setVocation(VOCATION.ID.DRUID)
		player:addFamiliar(grovebeast)
		local citizen = player:getSex() == PLAYERSEX_FEMALE and 136 or 128

		t:main(function()
			-- The data of a server can be different, so what was there before the reload is what must be there after it.
			local hadOutfit = player:hasOutfit(citizen)
			local hadFamiliar = player:hasFamiliar(grovebeast)
			local mount = Mount(1)
			local mountName = mount and mount:getName()

			t:equal(Game.reload(RELOAD_TYPE_OUTFITS), true)
			t:equal(Game.reload(RELOAD_TYPE_MOUNTS), true)
			t:equal(Game.reload(RELOAD_TYPE_FAMILIARS), true)

			t:equal(player:hasOutfit(citizen), hadOutfit)
			t:equal(player:hasFamiliar(grovebeast), hadFamiliar)
			if mountName then
				t:equal(Mount(1):getName(), mountName)
				t:equal(Mount(mountName):getId(), 1)
			end
		end)
	end)
end)
