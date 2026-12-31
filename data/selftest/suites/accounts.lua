-- The account of a player, whose row the website changes while the player is online.

local day = 24 * 60 * 60

local function readAccount(id)
	local resultId = db.storeQuery("SELECT `type`, `premdays`, `lastday`, `premdays_purchased` FROM `accounts` WHERE `id` = " .. id)
	local account = {}
	for _, column in ipairs({ "type", "premdays", "lastday", "premdays_purchased" }) do
		account[column] = Result.getNumber(resultId, column)
	end
	Result.free(resultId)
	return account
end

SelfTest.suite("accounts", { description = "what the game writes in the account" }, function(suite)
	suite:test("the premium days of the website stay when the game adds and removes some", { exclusive = true }, function(t)
		local player = t:player()
		local id = player:getAccountId()
		local before = readAccount(id)
		t:cleanup(function()
			db.query(string.format("UPDATE `accounts` SET `premdays` = %d, `lastday` = %d, `premdays_purchased` = %d WHERE `id` = %d", before.premdays, before.lastday, before.premdays_purchased, id))
		end)

		-- One more hour, so the count of days does not change during the test.
		local lastDay = os.time() + 40 * day + 60 * 60
		db.query(string.format("UPDATE `accounts` SET `premdays` = 40, `lastday` = %d, `premdays_purchased` = 40 WHERE `id` = %d", lastDay, id))

		t:equal(player:addPremiumDays(5), true)
		local added = readAccount(id)
		t:equal(added.premdays, 45)
		t:near(added.lastday, lastDay + 5 * day, 5)
		t:equal(added.premdays_purchased, 45)

		db.query(string.format("UPDATE `accounts` SET `lastday` = `lastday` + %d WHERE `id` = %d", 10 * day, id))
		t:equal(player:removePremiumDays(3), true)
		local removed = readAccount(id)
		t:equal(removed.premdays, 52)
		t:near(removed.lastday, lastDay + 12 * day, 5)
	end)
end)
