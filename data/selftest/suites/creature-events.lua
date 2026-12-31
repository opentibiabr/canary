-- The events that a script registers on one creature: CreatureEvent and creature:registerEvent.

-- Registers an event that only writes in the list that it ran, and accepts.
local function newLogger(t, calls, eventName, text)
	return t:creatureEvent(eventName, function(...)
		calls[#calls + 1] = text or eventName
		if eventName == "onHealthChange" then
			return select(3, ...)
		end
		return true
	end)
end

SelfTest.suite("creature-events", { description = "think, damage, death, kill and advance of one creature" }, function(suite)
	-- Registration

	suite:test("an event runs only for the creatures that registered it", function(t)
		local calls = {}
		local name = newLogger(t, calls, "onHealthChange")
		local registered, other = t:monster(), t:monster()
		t:equal(registered:registerEvent(name), true)

		t:hurt(other, 10)
		t:equal(#calls, 0, "the other monster")
		t:hurt(registered, 10)
		t:equal(#calls, 1, "the registered monster")
	end)

	suite:test("an event registered twice on a creature runs once", function(t)
		local calls = {}
		local name = newLogger(t, calls, "onHealthChange")
		local monster = t:monster()
		t:equal(monster:registerEvent(name), true)
		t:equal(monster:registerEvent(name), false)
		t:hurt(monster, 10)
		t:equal(#calls, 1)
	end)

	suite:test("an event that was removed from a creature does not run", function(t)
		local calls = {}
		local removed = newLogger(t, calls, "onHealthChange", "removed")
		local kept = newLogger(t, calls, "onHealthChange", "kept")
		local monster = t:monster()
		monster:registerEvent(removed)
		monster:registerEvent(kept)

		t:equal(monster:unregisterEvent(removed), true)
		t:hurt(monster, 10)
		t:equal(table.concat(calls, " "), "kept")

		t:equal(monster:unregisterEvent(kept), true)
		t:equal(monster:unregisterEvent(kept), false, "it is not there anymore")
		t:hurt(monster, 10)
		t:equal(#calls, 1)
	end)

	suite:test("a name that does not exist is not registered", function(t)
		t:equal(t:monster():registerEvent("SelfTest of nobody"), false)
	end)

	suite:test("a second event with the same name is ignored", function(t)
		local calls = {}
		local name = newLogger(t, calls, "onHealthChange", "first")
		local isRegistered = t:main(function()
			local event = CreatureEvent(name)
			event.onHealthChange = function(...)
				calls[#calls + 1] = "second"
				return select(3, ...)
			end
			return event:register()
		end)
		t:equal(isRegistered, false)

		local monster = t:monster()
		monster:registerEvent(name)
		t:hurt(monster, 10)
		t:equal(table.concat(calls, " "), "first")
	end)

	suite:test("a creature lists its events by type", function(t)
		local monster = t:monster()
		local death = newLogger(t, {}, "onDeath")
		local think = newLogger(t, {}, "onThink")
		monster:registerEvent(death)
		monster:registerEvent(think)
		t:contains(monster:getEvents(CREATURE_EVENT_DEATH), death)
		t:contains(monster:getEvents(CREATURE_EVENT_THINK), think)
		t:equal(#monster:getEvents(CREATURE_EVENT_KILL), 0)
	end)

	suite:test("events can enter and leave in the middle of a call", function(t)
		local calls = {}
		local late = newLogger(t, calls, "onHealthChange", "late")
		local early
		early = t:creatureEvent("onHealthChange", function(creature, _, ...)
			calls[#calls + 1] = "early"
			creature:unregisterEvent(early)
			creature:registerEvent(late)
			return ...
		end)
		local monster = t:monster()
		monster:registerEvent(early)

		t:hurt(monster, 10)
		t:equal(table.concat(calls, " "), "early", "the new event waits for the next time")
		t:hurt(monster, 10)
		t:equal(table.concat(calls, " "), "early late")
		t:equal(monster:getHealth(), 980)
	end)

	-- Think

	suite:test("onThink runs once per second until it is removed", { timeout = 60000 }, function(t)
		local times = {}
		local monster = t:monster()
		local name = t:creatureEvent("onThink", function(creature, interval)
			t:equal(creature, monster)
			t:equal(interval, 1000)
			times[#times + 1] = systemTime()
			return true
		end)
		-- A monster without players around sleeps, and one with a condition does not.
		local light = Condition(CONDITION_LIGHT)
		light:setParameter(CONDITION_PARAM_TICKS, 60000)
		monster:addCondition(light)
		monster:registerEvent(name)

		t:waitForPace(times, 1000)

		monster:unregisterEvent(name)
		local count = #times
		t:sleep(2500)
		t:equal(#times, count, "it does not run anymore")
	end)

	-- Health

	suite:test("onHealthChange receives the damage", function(t)
		local monster, attacker = t:monster(), t:monster({ fighter = true })
		local calls, received = 0, nil
		monster:registerEvent(t:creatureEvent("onHealthChange", function(creature, from, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
			calls = calls + 1
			received = primaryDamage
			t:equal(creature, monster)
			t:equal(from, attacker)
			t:equal(primaryType, COMBAT_FIREDAMAGE)
			t:equal(secondaryDamage, 0)
			t:equal(secondaryType, COMBAT_NONE)
			t:equal(origin, ORIGIN_SPELL)
			return primaryDamage, primaryType, secondaryDamage, secondaryType
		end))
		local damage = t:hurt(monster, 60, attacker)
		t:equal(calls, 1)
		t:near(received, damage, 1, "the server cuts the decimals")
		t:equal(monster:getHealth(), 1000 - received)
	end)

	suite:test("onHealthChange receives nil when nobody attacks", function(t)
		local monster = t:monster()
		local origins = {}
		monster:registerEvent(t:creatureEvent("onHealthChange", function(_, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
			t:equal(attacker, nil)
			origins[#origins + 1] = origin
			return primaryDamage, primaryType, secondaryDamage, secondaryType
		end))
		t:hurt(monster, 10)
		local poison = Condition(CONDITION_POISON)
		poison:addDamage(1, 1000, -10)
		monster:addCondition(poison)
		t:equal(table.concat(origins, " "), ORIGIN_SPELL .. " " .. ORIGIN_CONDITION)
		t:equal(monster:getHealth(), 980)
	end)

	suite:test("onHealthChange replaces the damage", function(t)
		local answers = {
			{ "more damage", { 200, COMBAT_FIREDAMAGE, 0, COMBAT_NONE }, 800 },
			{ "two damages", { 100, COMBAT_FIREDAMAGE, 50, COMBAT_ICEDAMAGE }, 850 },
			{ "no damage", { 0, COMBAT_FIREDAMAGE, 0, COMBAT_NONE }, 1000 },
		}
		for _, answer in ipairs(answers) do
			local where, values, health = unpack(answer)
			local monster = t:monster()
			monster:registerEvent(t:creatureEvent("onHealthChange", function()
				return unpack(values)
			end))
			t:hurt(monster, 10)
			t:equal(monster:getHealth(), health, where)
		end
	end)

	suite:test("onHealthChange warns once about a negative damage", function(t)
		local monster = t:monster()
		local name = t:creatureEvent("onHealthChange", function(_, _, primaryDamage, primaryType, secondaryDamage, secondaryType)
			return -primaryDamage, primaryType, secondaryDamage, secondaryType
		end)
		monster:registerEvent(name)
		t:expectLog("Event " .. name .. "] Wrong return of onHealthChange")
		t:hurt(monster, 10)
		t:hurt(monster, 10)
		t:equal(monster:getHealth(), 980, "the amount still counts as damage")
	end)

	suite:test("onHealthChange can turn damage into healing", function(t)
		local monster = t:monster()
		monster:setHealth(500)
		monster:registerEvent(t:creatureEvent("onHealthChange", function()
			return 100, COMBAT_HEALING, 0, COMBAT_NONE
		end))
		t:hurt(monster, 10)
		t:equal(monster:getHealth(), 600)
	end)

	suite:test("onHealthChange also runs for healing", function(t)
		local monster = t:monster()
		monster:setHealth(500)
		monster:registerEvent(t:creatureEvent("onHealthChange", function(_, _, primaryDamage, primaryType, secondaryDamage, secondaryType)
			t:equal(primaryDamage, 40)
			t:equal(primaryType, COMBAT_HEALING)
			return primaryDamage * 2, primaryType, secondaryDamage, secondaryType
		end))
		doTargetCombatHealth(0, monster, COMBAT_HEALING, 40, 40, CONST_ME_NONE)
		t:equal(monster:getHealth(), 580)
	end)

	suite:test("each onHealthChange receives what the previous one returned", function(t)
		local monster = t:monster()
		local seen = {}
		for _ = 1, 3 do
			monster:registerEvent(t:creatureEvent("onHealthChange", function(_, _, primaryDamage, primaryType, secondaryDamage, secondaryType)
				seen[#seen + 1] = primaryDamage
				return primaryDamage * 2, primaryType, secondaryDamage, secondaryType
			end))
		end
		t:hurt(monster, 10)
		t:equal(table.concat(seen, " "), "10 20 40")
		t:equal(monster:getHealth(), 920)
	end)

	suite:test("onHealthChange can hurt another creature", function(t)
		local monster, other = t:monster(), t:monster()
		local calls = {}
		other:registerEvent(newLogger(t, calls, "onHealthChange"))
		monster:registerEvent(t:creatureEvent("onHealthChange", function(_, _, primaryDamage, ...)
			t:hurt(other, 25)
			return primaryDamage, ...
		end))
		t:hurt(monster, 10)
		t:equal(#calls, 1)
		t:equal(monster:getHealth(), 990)
		t:equal(other:getHealth(), 975)
	end)

	-- Mana. A monster has none, so the tests use a player.

	suite:test("onManaChange receives the mana and replaces it", function(t)
		local player = t:player()
		player:setMaxMana(1000)
		player:addMana(-player:getMana())
		local calls = 0
		player:registerEvent(t:creatureEvent("onManaChange", function(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
			calls = calls + 1
			t:equal(creature:getName(), player:getName())
			t:equal(attacker, nil)
			t:equal(primaryDamage, 50)
			t:equal(primaryType, COMBAT_MANADRAIN)
			t:equal(secondaryDamage, 0)
			t:equal(origin, ORIGIN_SPELL)
			return 70, primaryType, 5, secondaryType
		end))
		doTargetCombatMana(0, player, 50, 50, CONST_ME_NONE)
		t:equal(calls, 1)
		t:equal(player:getMana(), 75)
	end)

	-- Death

	suite:test("the events of a death run in order, each one once", function(t)
		local calls = {}
		local monster = t:monster()
		-- The order of the registration is another one on purpose.
		for _, eventName in ipairs({ "onDeath", "onPrepareDeath", "onHealthChange" }) do
			monster:registerEvent(newLogger(t, calls, eventName))
		end
		t:hurt(monster, 400)
		t:equal(table.concat(calls, " "), "onHealthChange", "the monster is still alive")
		t:hurt(monster, 600)
		t:waitForDeath(monster)
		t:equal(table.concat(calls, " "), "onHealthChange onHealthChange onPrepareDeath onDeath")
	end)

	suite:test("events of the same type run in the order of the registration", function(t)
		local calls = {}
		local monster = t:monster()
		local first, second = newLogger(t, calls, "onDeath", "first"), newLogger(t, calls, "onDeath", "second")
		local third = newLogger(t, calls, "onDeath", "third")
		monster:registerEvent(second)
		monster:registerEvent(third)
		monster:registerEvent(first)
		t:hurt(monster, 1000)
		t:waitForDeath(monster)
		t:equal(table.concat(calls, " "), "second third first")
	end)

	suite:test("onPrepareDeath receives the killer and the damage", function(t)
		local monster, killer = t:monster(), t:monster({ fighter = true })
		local calls = 0
		monster:registerEvent(t:creatureEvent("onPrepareDeath", function(creature, from, realDamage)
			calls = calls + 1
			t:equal(creature, monster)
			t:equal(from, killer)
			t:equal(realDamage, 1000, "only the health that it had")
			t:equal(creature:getHealth(), 1000, "the damage comes later")
			return true
		end))
		t:hurt(monster, 5000, killer)
		t:waitForDeath(monster)
		t:equal(calls, 1)
	end)

	suite:test("onPrepareDeath that returns false stops the death", function(t)
		local calls = {}
		local canDie = false
		local monster = t:monster()
		monster:registerEvent(t:creatureEvent("onPrepareDeath", function(_, killer)
			t:equal(killer, nil)
			calls[#calls + 1] = "onPrepareDeath"
			return canDie
		end))
		monster:registerEvent(newLogger(t, calls, "onPrepareDeath", "second"))
		monster:registerEvent(newLogger(t, calls, "onDeath"))

		t:hurt(monster, 5000)
		t:sleep(500)
		t:equal(table.concat(calls, " "), "onPrepareDeath", "the next events do not run")
		t:equal(monster:isRemoved(), false)
		t:equal(monster:getHealth(), 1000, "the damage is lost")

		canDie = true
		t:hurt(monster, 5000)
		t:waitForDeath(monster)
		t:equal(table.concat(calls, " "), "onPrepareDeath onPrepareDeath second onDeath")
	end)

	suite:test("onDeath receives the corpse and the killers", function(t)
		local monster = t:monster()
		local most, last = t:monster({ fighter = true }), t:monster({ fighter = true })
		local position = monster:getPosition()
		local calls = 0
		monster:registerEvent(t:creatureEvent("onDeath", function(creature, corpse, lastHitKiller, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified)
			calls = calls + 1
			t:equal(creature, monster)
			t:equal(corpse:getPosition(), position)
			t:equal(corpse:getId(), creature:getType():corpseId())
			t:equal(lastHitKiller, last)
			t:equal(mostDamageKiller, most)
			t:equal(lastHitUnjustified, false)
			t:equal(mostDamageUnjustified, false)
			return true
		end))
		t:hurt(monster, 900, most)
		t:hurt(monster, 100, last)
		t:waitForDeath(monster)
		t:equal(calls, 1)
	end)

	suite:test("onDeath receives nil when nobody killed", function(t)
		local monster = t:monster()
		local calls = 0
		monster:registerEvent(t:creatureEvent("onDeath", function(_, corpse, ...)
			calls = calls + 1
			local lastHitKiller, mostDamageKiller = ...
			t:truthy(corpse, "the corpse")
			t:equal(lastHitKiller, nil)
			t:equal(mostDamageKiller, nil)
			t:equal(select("#", ...), 4)
			return true
		end))
		t:hurt(monster, 1000)
		t:waitForDeath(monster)
		t:equal(calls, 1)
	end)

	suite:test("a monster that is only removed does not die", function(t)
		local calls = {}
		local monster = t:monster()
		monster:registerEvent(newLogger(t, calls, "onPrepareDeath"))
		monster:registerEvent(newLogger(t, calls, "onDeath"))
		monster:remove()
		t:sleep(300)
		t:equal(#calls, 0)
	end)

	suite:test("onKill runs for who did the most damage, and warns", function(t)
		local monster = t:monster()
		local most, last = t:monster({ fighter = true }), t:monster({ fighter = true })
		local killers = {}
		local name = t:creatureEvent("onKill", function(creature, target, lastHit)
			killers[#killers + 1] = creature:getId()
			t:equal(target, monster)
			t:equal(type(lastHit), "boolean")
		end)
		most:registerEvent(name)
		t:expectLog("event " .. name .. "] Deprecated use of onKill event")

		t:hurt(monster, 900, most)
		t:hurt(monster, 100, last)
		t:waitForDeath(monster)
		t:equal(#killers, 1)
		t:equal(killers[1], most:getId())
	end)

	-- Advance. It does not need creature:registerEvent, because it runs for every player.

	suite:test("onAdvance receives the skill and both levels", function(t)
		local player = t:player()
		player:setLevel(20)
		player:setSkillLevel(SKILL_SWORD, 10)
		local calls = {}
		t:creatureEvent("onAdvance", function(who, skill, oldLevel, newLevel)
			if who == player then
				calls[#calls + 1] = string.format("%d:%d-%d", skill, oldLevel, newLevel)
			end
			return true
		end)

		player:addExperience(Game.getExperienceForLevel(23) - Game.getExperienceForLevel(20))
		t:equal(table.concat(calls, " "), string.format("%d:20-23", SKILL_LEVEL), "many levels are one advance")
		-- The last argument leaves out the rates of the server.
		player:addSkillTries(SKILL_SWORD, player:getVocation():getRequiredSkillTries(SKILL_SWORD, 11), true)
		t:equal(calls[2], string.format("%d:10-11", SKILL_SWORD), "a skill")
	end)

	suite:test("onAdvance that returns false stops the next ones", function(t)
		local player = t:player()
		player:setLevel(20)
		local calls = {}
		for number = 1, 2 do
			t:creatureEvent("onAdvance", function(who)
				if who ~= player then
					return true
				end
				calls[#calls + 1] = number
				return false
			end)
		end
		player:addExperience(Game.getExperienceForLevel(21) - Game.getExperienceForLevel(20))
		t:equal(#calls, 1)
		t:equal(player:getLevel(), 21, "the level stays")
	end)
end)
