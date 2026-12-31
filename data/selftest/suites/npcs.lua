-- The functions that the script of an NPC gives to the server. What a player says, buys and sells needs a client.

local names = { "onAppear", "onMove", "onDisappear" }

SelfTest.suite("npcs", { description = "the functions of the script of an NPC" }, function(suite)
	suite:test("an NPC sees a creature that appears, walks and disappears", function(t)
		local position = t:place()
		local calls = {}
		local npc
		t:main(function()
			local npcType = Game.createNpcType("Self Test Npc")
			npcType:register({ name = "Self Test Npc", description = "a self test npc", health = 100, maxHealth = 100, walkInterval = 0, walkRadius = 0, outfit = { lookType = 128 } })
			for _, name in ipairs(names) do
				npcType[name] = t:callback(function(self, creature, from, to)
					calls[#calls + 1] = { name = name, npc = self:getName(), creature = creature:getId(), from = from, to = to }
					return true
				end)
			end
			npc = Game.createNpc("Self Test Npc", position, false, true)
		end)
		t:truthy(npc, "the NPC is in the world")
		t:cleanup(function()
			npc:remove()
		end)

		-- Other creatures of the map can be near, so only the calls of this monster count.
		local function check(monsterId, name)
			local found
			for _, call in ipairs(calls) do
				if call.creature == monsterId then
					t:equal(found, nil, "one call")
					found = call
				end
			end
			t:truthy(found, name)
			t:equal(found.name, name)
			t:equal(found.npc, "Self Test Npc")
			calls = {}
			return found
		end

		local monster = t:monster()
		local monsterId = monster:getId()
		monster:teleportTo(position, true)
		calls = {}

		local from = monster:getPosition()
		local to = Position(from.x + 1, from.y, from.z)
		monster:teleportTo(to, true)
		local move = check(monsterId, "onMove")
		t:equal(move.from, from)
		t:equal(move.to, monster:getPosition())

		monster:remove()
		check(monsterId, "onDisappear")

		local other = t:monster({ position = from })
		check(other:getId(), "onAppear")
	end)
end)
