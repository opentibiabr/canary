-- The events of the whole server: EventCallback. The rules are in data/scripts/eventcallbacks/README.md.
--
-- The callbacks of the scripts run together with the ones of the tests. The ones that change values have the priority 100.

-- The tests look at the order of the callbacks, so two of them cannot share the slots.
SelfTest.suite("event-callbacks", { description = "order, refusals and new values of the event callbacks", exclusive = true }, function(suite)
	-- Changes the outfit of a monster with these callbacks, which are { priority, text, answer }. Returns their order and the outfit.
	local function changeOutfit(t, callbacks)
		local monster = t:monster()
		local calls = {}
		for _, callback in ipairs(callbacks) do
			local priority, text, answer = unpack(callback)
			t:eventCallback("creatureOnChangeOutfit", function(creature, outfit)
				if creature ~= monster then
					return true
				end
				t:equal(outfit.lookType, 130)
				calls[#calls + 1] = text
				return answer
			end, priority)
		end
		monster:setOutfit({ lookType = 130 })
		return table.concat(calls, " "), monster:getOutfit().lookType
	end

	-- Order

	suite:test("the highest priority is the first", function(t)
		local calls, lookType = changeOutfit(t, { { -10, "low", true }, { 0, "normal", true }, { 10, "high", true } })
		t:equal(calls, "high normal low")
		t:equal(lookType, 130)
	end)

	suite:test("callbacks with the same priority run in the order of the registration", function(t)
		local calls = changeOutfit(t, { { 0, "first", true }, { 0, "second", true }, { 0, "third", true } })
		t:equal(calls, "first second third")
	end)

	suite:test("the priority has limits", function(t)
		local callback = EventCallback("SelfTest priority")
		t:equal(callback:priority(), 0, "the default")
		callback:priority(5000)
		t:equal(callback:priority(), 1000)
		callback:priority(-5000)
		t:equal(callback:priority(), -1000)
	end)

	suite:test("a second callback with the same name is refused", function(t)
		local calls = 0
		local monster = t:monster()
		local function count(creature)
			if creature == monster then
				calls = calls + 1
			end
			return true
		end
		local name = t:eventCallback("creatureOnChangeOutfit", count)
		t:expectLog("EventCallback is duplicated for event with name: " .. name)
		t:main(function()
			local callback = EventCallback(name)
			callback.creatureOnChangeOutfit = count
			t:falsy(callback:register())
		end)
		monster:setOutfit({ lookType = 130 })
		t:equal(calls, 1)
	end)

	suite:test("a callback that is registered by a running event begins with the next one", function(t)
		local monster = t:monster()
		local calls = {}
		local isOver = false
		t:cleanup(function()
			isOver = true
		end)
		local function note(text)
			return function(creature)
				if creature == monster and not isOver then
					calls[#calls + 1] = text
				end
				return true
			end
		end

		local isRegistered = false
		t:eventCallback("creatureOnChangeOutfit", function(creature)
			if creature == monster and not isRegistered then
				isRegistered = true
				-- Not with t:eventCallback, because its callback can be older than the test. These stay until the next reload, and
				-- there are many of them so the list has to grow.
				for number = 1, 20 do
					local callback = EventCallback(string.format("SelfTest new %d %d", systemTime(), number))
					callback.creatureOnChangeOutfit = note("new")
					t:equal(callback:register(), true)
				end
			end
			return note("old")(creature)
		end, 10)
		t:eventCallback("creatureOnChangeOutfit", note("last"), -10)

		monster:setOutfit({ lookType = 130 })
		t:equal(table.concat(calls, " "), "old last")
		calls = {}
		monster:setOutfit({ lookType = 131 })
		t:equal(table.concat(calls, " "), "old " .. string.rep("new ", 20) .. "last")
	end)

	-- Events that ask for permission

	suite:test("false refuses, and the next callbacks do not run", function(t)
		local calls, lookType = changeOutfit(t, { { 10, "first", true }, { 0, "second", false }, { -10, "third", true } })
		t:equal(calls, "first second")
		t:notEqual(lookType, 130)
	end)

	suite:test("a callback that returns nothing refuses", function(t)
		local calls, lookType = changeOutfit(t, { { 0, "only", nil } })
		t:equal(calls, "only")
		t:notEqual(lookType, 130)
	end)

	suite:test("a reason or a boolean decides if a creature can be a target", function(t)
		local answers = {
			{ RETURNVALUE_NOERROR, true },
			{ true, true },
			{ RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE, false },
			{ false, false },
		}
		for _, answer in ipairs(answers) do
			local value, isAllowed = unpack(answer)
			local monster = t:monster()
			local calls = {}
			for number, reason in ipairs({ value, RETURNVALUE_NOERROR }) do
				t:eventCallback("creatureOnTargetCombat", function(attacker, target)
					if target ~= monster then
						return true
					end
					t:equal(attacker, nil)
					calls[#calls + 1] = number
					return reason
				end)
			end
			t:hurt(monster, 100)
			t:equal(monster:getHealth(), isAllowed and 900 or 1000, "the answer " .. tostring(value))
			t:equal(#calls, isAllowed and 2 or 1, "the answer " .. tostring(value))
		end
	end)

	-- Events with values that a script can replace

	-- Gives tries of a skill to a player with these answers, and returns what each callback received and the tries of the player.
	local function addTries(t, tries, answers)
		local player = t:player()
		player:setVocation(VOCATION.ID.KNIGHT)
		player:setSkillLevel(SKILL_SWORD, 10)
		local received = {}
		for index, answer in ipairs(answers) do
			-- Below the script of the server, which applies the rates.
			t:eventCallback("playerOnGainSkillTries", function(who, skill, count)
				if who == player then
					t:equal(skill, SKILL_SWORD)
					received[index] = count
					return answer.value
				end
			end, 90)
		end
		player:addSkillTries(SKILL_SWORD, tries)
		return received, player:getSkillTries(SKILL_SWORD)
	end

	suite:test("a number replaces the value, and the next callback receives it", function(t)
		local received, tries = addTries(t, 1, { { value = 5 }, { value = 7 } })
		t:equal(received[2], 5)
		t:equal(tries, 7)
	end)

	suite:test("without a number the value stays", function(t)
		local received, tries = addTries(t, 1, { { value = 5 }, {}, { value = "many" }, { value = true } })
		t:equal(received[3], 5, "after nothing")
		t:equal(received[4], 5, "after a text")
		t:equal(tries, 5, "after a boolean")
	end)

	suite:test("the decimals are cut, and a negative number is zero", function(t)
		local received, tries = addTries(t, 1, { { value = 7.9 }, { value = -3 } })
		t:equal(received[2], 7)
		t:equal(tries, 0)
	end)

	suite:test("the experience has two values and two events", function(t)
		local player = t:player()
		player:setLevel(100)
		local before = player:getExperience()
		local calls = {}
		t:eventCallback("playerOnGainExperience", function(who, target, exp, rawExp)
			if who == player then
				t:equal(target, nil)
				calls[#calls + 1] = string.format("gain %d %d", exp, rawExp)
				return exp * 2, rawExp + 1
			end
		end)
		t:eventCallback("playerOnCalculateExperience", function(who, _, exp, rawExp)
			if who == player then
				calls[#calls + 1] = string.format("calculate %d %d", exp, rawExp)
				return exp + 5
			end
		end)
		player:addExperience(100)
		t:equal(table.concat(calls, ", "), "gain 100 100, calculate 200 101")
		t:equal(player:getExperience(), before + 205)
	end)

	suite:test("the lost experience can change", function(t)
		local player = t:player()
		player:setLevel(100)
		local before = player:getExperience()
		t:eventCallback("playerOnLoseExperience", function(who, exp)
			if who == player then
				t:equal(exp, 100)
				return 30
			end
		end)
		player:removeExperience(100)
		t:equal(player:getExperience(), before - 30)
	end)

	suite:test("creatureOnDrainHealth receives and replaces the damage", function(t)
		local monster = t:monster()
		local calls = 0
		t:eventCallback("creatureOnDrainHealth", function(creature, attacker, typePrimary, damagePrimary, typeSecondary, damageSecondary)
			if creature ~= monster then
				return
			end
			calls = calls + 1
			t:equal(attacker, nil)
			t:equal(typePrimary, COMBAT_FIREDAMAGE)
			t:equal(damagePrimary, 100)
			t:equal(typeSecondary, COMBAT_NONE)
			t:equal(damageSecondary, 0)
			return COMBAT_ICEDAMAGE, 40, COMBAT_ENERGYDAMAGE, 3
		end)
		t:hurt(monster, 100)
		t:equal(calls, 1)
		t:equal(monster:getHealth(), 957)
	end)

	suite:test("creatureOnCombat changes the fields of the damage", function(t)
		local monster = t:monster()
		t:eventCallback("creatureOnCombat", function(attacker, target, damage)
			if target == monster then
				t:equal(attacker, nil)
				t:equal(damage.primary.type, COMBAT_FIREDAMAGE)
				t:equal(damage.primary.value, -100)
				t:equal(damage.origin, ORIGIN_SPELL)
				damage.primary.value = -250
			end
		end)
		t:hurt(monster, 100)
		t:equal(monster:getHealth(), 750)
	end)

	suite:test("all the callbacks of creatureOnCombat change the same damage", function(t)
		local monster = t:monster()
		local received = {}
		for _, bonus in ipairs({ 10, 20, 30 }) do
			t:eventCallback("creatureOnCombat", function(_, target, damage)
				if target == monster then
					received[#received + 1] = damage.primary.value
					damage.primary.value = damage.primary.value - bonus
					-- An event without an answer goes on after a refusal.
					return false
				end
			end)
		end
		t:hurt(monster, 100)
		t:equal(table.concat(received, " "), "-100 -110 -130")
		t:equal(monster:getHealth(), 840)
	end)

	suite:test("creatureOnCombat can add a second damage and change the type", function(t)
		local monster = t:monster()
		local types = {}
		t:eventCallback("creatureOnCombat", function(_, target, damage)
			if target == monster then
				damage.primary.type = COMBAT_ICEDAMAGE
				damage.secondary = { type = COMBAT_ENERGYDAMAGE, value = -7 }
			end
		end)
		t:eventCallback("creatureOnDrainHealth", function(creature, _, typePrimary, damagePrimary, typeSecondary, damageSecondary)
			if creature == monster then
				types[#types + 1] = string.format("%d %d %d %d", typePrimary, damagePrimary, typeSecondary, damageSecondary)
			end
		end)
		t:hurt(monster, 100)
		t:equal(table.concat(types, ", "), string.format("%d 100 %d 7", COMBAT_ICEDAMAGE, COMBAT_ENERGYDAMAGE))
		t:equal(monster:getHealth(), 893)
	end)

	-- Events that only tell what happened

	suite:test("playerOnStorageUpdate receives the new and the old value", function(t)
		local storage = 2099999999
		local player = t:player()
		local calls = {}
		t:eventCallback("playerOnStorageUpdate", function(who, key, value, oldValue)
			if who == player and key == storage then
				calls[#calls + 1] = string.format("%d>%d", oldValue, value)
			end
		end)
		player:setStorageValue(storage, 1)
		player:setStorageValue(storage, 5)
		t:equal(table.concat(calls, " "), "-1>1 1>5")
	end)

	suite:test("a zone tells who enters and leaves, and can refuse", function(t)
		local inside, outside = t:place(), t:place()
		local zone = Zone("selftest.zone")
		t:cleanup(function()
			zone:subtractArea(inside, inside)
		end)
		zone:addArea(inside, inside)

		local calls = {}
		local isOpen = true
		for _, eventName in ipairs({ "zoneBeforeCreatureEnter", "zoneAfterCreatureEnter", "zoneBeforeCreatureLeave", "zoneAfterCreatureLeave" }) do
			t:eventCallback(eventName, function(where, creature)
				if where == zone then
					t:equal(creature:getName(), "Self Test Dummy")
					calls[#calls + 1] = eventName
				end
				return where ~= zone or isOpen
			end)
		end

		local monster = t:monster({ position = outside })
		t:equal(#calls, 0, "outside")
		monster:teleportTo(inside)
		t:equal(table.concat(calls, " "), "zoneBeforeCreatureEnter zoneAfterCreatureEnter")
		t:equal(#zone:getMonsters(), 1)

		calls = {}
		isOpen = false
		monster:teleportTo(outside)
		t:equal(table.concat(calls, " "), "zoneBeforeCreatureLeave", "the refusal is the end")
		t:equal(monster:getPosition(), inside)

		calls = {}
		isOpen = true
		monster:teleportTo(outside)
		t:equal(table.concat(calls, " "), "zoneBeforeCreatureLeave zoneAfterCreatureLeave")
		t:equal(#zone:getMonsters(), 0)
	end)

	suite:test("the loot has an event to fill it and one for after", function(t)
		if configManager.getNumber(configKeys.RATE_LOOT) <= 0 then
			t:skip("rateLoot is 0 in this server")
		end
		local monster = t:monster()
		local position = monster:getPosition()
		local calls = {}
		for _, eventName in ipairs({ "monsterPostDropLoot", "monsterOnDropLoot" }) do
			t:eventCallback(eventName, function(who, corpse)
				if who == monster then
					t:equal(corpse:getPosition(), position)
					calls[#calls + 1] = eventName
				end
			end)
		end
		t:hurt(monster, 1000)
		t:waitForDeath(monster)
		t:equal(table.concat(calls, " "), "monsterOnDropLoot monsterPostDropLoot")
	end)
end)
