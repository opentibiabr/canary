-- The items of the map that do something with what is put on them: a dustbin, a teleport and a mailbox.

local dustbinId = 2526
local teleportId = 1949
local mailboxId = 3501
local letterId = 3505

SelfTest.suite("map-items", { description = "a dustbin, a teleport and a mailbox" }, function(suite)
	-- The item in a free place, and in another one a letter to move there.
	local function prepare(t, itemId)
		local position, start = t:place(), t:place()
		local item = Game.createItem(itemId, 1, position)
		t:truthy(item, "the item is there")
		local letter = Game.createItem(letterId, 1, start)
		t:truthy(letter, "the letter is there")
		t:cleanup(function()
			for _, place in ipairs({ position, start }) do
				for _, id in ipairs({ letterId, itemId }) do
					local left = Tile(place):getItemById(id)
					if left then
						left:remove()
					end
				end
			end
		end)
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
