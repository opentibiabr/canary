-- The groups of groups.xml and the flags of a player.

local playerGroupId = 1
local godGroupId = 6

SelfTest.suite("groups", { description = "the flags of the groups and of a player" }, function(suite)
	suite:test("a flag changes only for one player of the group", function(t)
		local player, other = t:player(), t:player()
		t:equal(player:getGroup():getId(), other:getGroup():getId())
		t:equal(player:hasFlag(PlayerFlag_CanConvinceAll), false)

		player:setGroupFlag(PlayerFlag_CanConvinceAll)
		t:equal(player:hasFlag(PlayerFlag_CanConvinceAll), true)
		t:equal(other:hasFlag(PlayerFlag_CanConvinceAll), false, "the other player")
		t:equal(Group(playerGroupId):hasFlag(PlayerFlag_CanConvinceAll), false, "the group")

		player:removeGroupFlag(PlayerFlag_CanConvinceAll)
		t:equal(player:hasGroupFlag(PlayerFlag_CanConvinceAll), false)
	end)

	suite:test("the two names of a flag have the same value", function(t)
		t:equal(PlayerFlag_CanTalkRedChannel, CanTalkRedChannel)
		t:equal(PlayerFlag_NotGenerateLoot, NotGenerateLoot)
		t:notEqual(PlayerFlag_NotGenerateLoot, nil)
	end)

	suite:test("a group has the flags of the file", function(t)
		local god = Group(godGroupId)
		t:equal(god:hasFlag(PlayerFlag_CanEditHouses), true)
		t:equal(god:hasFlag(200), false, "a flag that does not exist")
		-- The value has more than 32 bits.
		t:truthy(god:getFlags() >= 2 ^ PlayerFlag_IgnoreProtectionZone, "all the flags")
		t:equal(Group(playerGroupId):getFlags(), 0)
	end)
end)
