-- The functions that the script of a monster gives to the server. An attack of a player needs a client.

local names = { "onSpawn", "onAppear", "onMove", "onSay", "onDisappear" }

SelfTest.suite("monsters", { description = "the functions of the script of a monster" }, function(suite)
	suite:test("a monster sees a creature that appears, walks, speaks and disappears", function(t)
		local position = t:place()
		local calls = {}
		local watcher
		t:main(function()
			-- It fails when an earlier run of the tests already made the type.
			local isNew, monsterType = pcall(Game.createMonsterType, "Self Test Watcher")
			if not isNew then
				monsterType = MonsterType("Self Test Watcher")
			end
			monsterType:register({
				description = "a self test watcher",
				experience = 0,
				outfit = { lookType = 128 },
				health = 100,
				maxHealth = 100,
				speed = 0,
				flags = { attackable = false, hostile = false, pushable = false },
			})
			for _, name in ipairs(names) do
				monsterType[name] = t:callback(function(self, creature, from, to)
					local call = { name = name, monster = self:getName(), from = from, to = to }
					if name == "onSpawn" then
						call.position = creature
					else
						call.creature = creature:getId()
					end
					calls[#calls + 1] = call
				end)
			end
			watcher = Game.createMonster("Self Test Watcher", position, false, true)
		end)
		t:truthy(watcher, "the monster is in the world")
		t:cleanup(function()
			watcher:remove()
		end)

		-- Other creatures of the map can be near, so only the calls that fit count.
		local function check(name, creatureId)
			local found
			for _, call in ipairs(calls) do
				if call.name == name and call.creature == creatureId then
					t:equal(found, nil, "one call")
					found = call
				end
			end
			t:truthy(found, name)
			t:equal(found.monster, "Self Test Watcher")
			calls = {}
			return found
		end

		t:equal(check("onSpawn").position, watcher:getPosition())

		local other = t:monster({ position = position })
		local otherId = other:getId()
		check("onAppear", otherId)

		local from = other:getPosition()
		local to = t:tileNextTo(position, from)
		t:equal(other:teleportTo(to, true), true)
		local move = check("onMove", otherId)
		t:equal(move.from, from)
		t:equal(move.to, to)

		other:say("self test", TALKTYPE_MONSTER_SAY)
		local speech = check("onSay", otherId)
		t:equal(speech.from, TALKTYPE_MONSTER_SAY)
		t:equal(speech.to, "self test")

		other:remove()
		check("onDisappear", otherId)
	end)
end)
