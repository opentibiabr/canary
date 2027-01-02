-- The groups of groups.xml and the flags of a player.

local playerGroupId = 1
local godGroupId = 6

SelfTest.suite("groups", { description = "the flags of the groups and of a player" }, function(suite)
	suite:test("a flag changes only for one player of the group", function(t)
		local player, other = t:player(), t:player()
		t:equal(player:getGroup():getId(), other:getGroup():getId())
		player:removeGroupFlag(PlayerFlag_CanConvinceAll)
		other:removeGroupFlag(PlayerFlag_CanConvinceAll)
		local ofGroup = Group(playerGroupId):hasFlag(PlayerFlag_CanConvinceAll)

		player:setGroupFlag(PlayerFlag_CanConvinceAll)
		t:equal(player:hasFlag(PlayerFlag_CanConvinceAll), true)
		t:equal(other:hasFlag(PlayerFlag_CanConvinceAll), false, "the other player")
		t:equal(Group(playerGroupId):hasFlag(PlayerFlag_CanConvinceAll), ofGroup, "the group")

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
		for _, flag in ipairs({ 200, 256 + PlayerFlag_CanEditHouses, -1 }) do
			t:equal(god:hasFlag(flag), false, "a flag that does not exist")
		end
		-- The value has more than 32 bits.
		t:truthy(god:getFlags() >= 2 ^ PlayerFlag_IgnoreProtectionZone, "all the flags")

		local group = Group(playerGroupId)
		for _, flag in ipairs({ PlayerFlag_CanEditHouses, PlayerFlag_CanConvinceAll, PlayerFlag_IgnoreProtectionZone }) do
			t:equal(math.floor(group:getFlags() / 2 ^ flag) % 2 == 1, group:hasFlag(flag))
		end
	end)
end)
