-- The scripts of the data pack at work: what a player sees when the server calls them. The other suites check the events with
-- functions of their own.

local isGlobalPack = DATA_DIRECTORY == "data-otservbr-global"

local function hasEvent(creature, eventType, name)
	return table.contains(creature:getEvents(eventType), name)
end

SelfTest.suite("scripts", { description = "bosses, encounters, familiars and monsters of the data pack" }, function(suite)
	suite:test("the fight of a boss with a reward starts when it appears and ends with its death", function(t)
		local boss = t:monster({ boss = true })
		local bossId = boss:getId()
		-- Only the death closes the fight, so a test that stops before it must do it.
		t:cleanup(function()
			GlobalBosses[bossId] = nil
		end)
		t:truthy(GlobalBosses[bossId], "the fight is open")
		t:truthy(hasEvent(boss, CREATURE_EVENT_DEATH, "BossDeath"), "BossDeath")
		t:truthy(hasEvent(boss, CREATURE_EVENT_THINK, "BossThink"), "BossThink")

		t:hurt(boss, 1000, t:monster({ fighter = true }))
		t:waitForDeath(boss)
		t:equal(GlobalBosses[bossId], nil, "the fight is closed")
	end)

	suite:test("an encounter creates its monsters and goes on when they are dead", { timeout = 60000 }, function(t)
		local position = t:place()
		local dummy = t:monster()
		local zone = Zone("selftest.encounter")
		zone:addArea(position, position)

		local monster, isLastStage
		local deaths = 0
		local encounter = Encounter("Self Test", { zone = zone, timeToSpawnMonsters = "1s" })
		t:removeCorpseLater(position, dummy:getType():corpseId())
		t:cleanup(function()
			encounter:reset()
			Encounter.registry[encounter.name] = nil
			if monster and not monster:isRemoved() then
				monster:remove()
			end
			zone:subtractArea(position, position)
		end)
		encounter
			:addSpawnMonsters({
				name = dummy:getName(),
				positions = { position },
				event = t:creatureEvent("onDeath", function()
					deaths = deaths + 1
					return true
				end),
				spawn = function(created)
					created:setMoveLocked(true)
					monster = created
				end,
			})
			:autoAdvance({ delay = "2s", monstersKilled = true })
		encounter:addStage({
			start = function()
				isLastStage = true
			end,
		})
		encounter:register()

		-- A script starts it from an event, and not from a coroutine.
		local hasStarted = t:main(function()
			return encounter:start()
		end)
		t:equal(hasStarted, true)
		t:waitUntil("the monster appears", 10000, function()
			return monster
		end)
		t:sleep(3000)
		t:falsy(isLastStage, "it waits for the death")

		t:hurt(monster, monster:getHealth())
		t:waitForDeath(monster)
		t:waitUntil("the next stage", 10000, function()
			return isLastStage
		end)
		t:equal(deaths, 1)
	end)

	suite:test("a character receives its familiar at level 200", function(t)
		local player = t:player()
		local familiar = FAMILIAR_ID[player:getVocation():getBaseId()]
		player:setLevel(199)
		player:setFamiliarLooktype(0)
		player:addExperience(Game.getExperienceForLevel(200) - Game.getExperienceForLevel(199))
		t:equal(player:getLevel(), 200)
		t:equal(player:getFamiliarLooktype(), familiar.id)
	end)

	suite:test("the login gives the player the events of the data pack", function(t)
		local player = t:caller()
		t:truthy(hasEvent(player, CREATURE_EVENT_DEATH, "PlayerDeath"), "PlayerDeath")
		t:truthy(hasEvent(player, CREATURE_EVENT_DEATH, "DropLoot"), "DropLoot")
		t:truthy(hasEvent(player, CREATURE_EVENT_HEALTHCHANGE, "BossParticipation"), "BossParticipation")
	end)

	if not isGlobalPack then
		return
	end

	suite:test("a monster that is invulnerable loses no health until it stops", function(t)
		local monster = t:monster()
		monster:setInvulnerable()
		t:hurt(monster, 500)
		t:equal(monster:getHealth(), 1000)
		monster:removeInvulnerable()
		t:hurt(monster, 500)
		t:equal(monster:getHealth(), 500)
	end)

	suite:test("the death of a white deer brings another one", function(t)
		local deer = t:monster({ name = "White Deer" })
		local position = deer:getPosition()
		-- The deer that were already near can be of a player.
		local known = {}
		for _, creature in ipairs(Game.getSpectators(position, false, false, 10, 10, 10, 10)) do
			known[creature:getId()] = true
		end
		local others = {}
		t:cleanup(function()
			for _, other in ipairs(others) do
				other:remove()
			end
		end)
		t:hurt(deer, deer:getHealth() * 10)
		t:waitForDeath(deer)
		for _, creature in ipairs(Game.getSpectators(position, false, false, 3, 3, 3, 3)) do
			if not known[creature:getId()] and table.contains({ "Enraged White Deer", "Desperate White Deer" }, creature:getName()) then
				others[#others + 1] = creature
			end
		end
		t:equal(#others, 1)
	end)

	suite:test("White Pale survives the first death", function(t)
		local boss = t:monster({ name = "White Pale" })
		boss:registerEvent("WhitePaleHeal")
		t:hurt(boss, boss:getMaxHealth() * 10)
		t:sleep(300)
		t:equal(boss:isRemoved(), false, "the first time")
		t:hurt(boss, boss:getMaxHealth() * 10)
		t:waitForDeath(boss)
	end)
end)
