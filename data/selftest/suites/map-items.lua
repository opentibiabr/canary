-- The items of the map that do something with what is put on them: a dustbin, a teleport and a mailbox.

local dustbinId = 2526
local teleportId = 1949
local mailboxId = 3501
local letterId = 3505

SelfTest.suite("map-items", { description = "a dustbin, a teleport and a mailbox" }, function(suite)
	-- The item in a free place, and in another one a letter to move there.
	local function prepare(t, itemId)
		local places = { t:place(), t:place() }
		local ids = { letterId, itemId }
		-- The cleanup removes by id, so nothing of the map can have the same ones.
		for _, place in ipairs(places) do
			for _, id in ipairs(ids) do
				t:equal(Tile(place):getItemById(id), nil)
			end
		end
		t:cleanup(function()
			for _, place in ipairs(places) do
				for _, id in ipairs(ids) do
					local left = Tile(place):getItemById(id)
					if left then
						left:remove()
					end
				end
			end
		end)

		local position, start = places[1], places[2]
		local item = Game.createItem(itemId, 1, position)
		t:truthy(item, "the item is there")
		local letter = Game.createItem(letterId, 1, start)
		t:truthy(letter, "the letter is there")
		return position, letter, item, start
	end

	suite:test("a dustbin destroys what is put on it", function(t)
		local position, letter, _, start = prepare(t, dustbinId)
		t:equal(letter:moveTo(position), true)
		t:equal(Tile(position):getItemById(letterId), nil)
		t:equal(Tile(start):getItemById(letterId), nil)
		t:truthy(Tile(position):getItemById(dustbinId), "the dustbin stays")
	end)

	suite:test("a teleport sends the item to its destination", function(t)
		local position, letter, teleport, start = prepare(t, teleportId)
		teleport:setDestination(start)
		t:equal(letter:moveTo(position), true)
		t:equal(Tile(position):getItemById(letterId), nil)
		t:truthy(Tile(start):getItemById(letterId), "the letter is in the destination")
	end)

	suite:test("a letter without a name stays on the mailbox", function(t)
		local position, letter = prepare(t, mailboxId)
		t:equal(letter:moveTo(position), true)
		t:truthy(Tile(position):getItemById(letterId), "the letter is not sent")
	end)
end)
