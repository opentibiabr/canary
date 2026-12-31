-- The registration of an item action. To use an item needs a client, so the unit tests cover the call of its function.
--
-- The server cannot remove an action, so no test here registers a new one: each one is refused, or wants an item that has an action.

-- The health potion, which has an action in the scripts of both data packs.
local potionId = 266

SelfTest.suite("actions", { description = "what the registration of an item action refuses" }, function(suite)
	suite:test("an action without a function is refused", function(t)
		t:expectLog("[Action::bindFunction] Failed to load event")
		t:main(function()
			local empty = Action()
			empty:id(potionId)
			t:equal(empty:register(), false, "without a function")

			local missing = Action()
			missing.onUse = nil
			missing:id(potionId)
			t:equal(missing:register(), false, "with a function that does not exist")
		end)
	end)

	suite:test("an item keeps its first action", function(t)
		t:expectLog("Duplicate registered item with id: " .. potionId)
		t:expectLog("missing id/aid/uid/position for one script event")
		t:main(function()
			local action = Action()
			action.onUse = function()
				return false
			end
			t:equal(action:id(potionId), true)
			t:equal(action:register(), true, "the answer only says that it has a function")
		end)
	end)
end)
