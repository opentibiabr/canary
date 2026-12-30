-- The rules are in docs/systems/vocations.md. The values are free to change in vocations.xml, so the tests only use the rules.

-- The tries of skill level 11. They do not come from the file.
local firstTries = {
	[SKILL_FIST] = 50,
	[SKILL_CLUB] = 50,
	[SKILL_SWORD] = 50,
	[SKILL_AXE] = 50,
	[SKILL_DISTANCE] = 30,
	[SKILL_SHIELD] = 100,
	[SKILL_FISHING] = 20,
}
local firstMana = 1600

local function allVocations()
	local vocations = {}
	for _, id in pairs(VOCATION.ID) do
		vocations[#vocations + 1] = Vocation(id)
	end
	return vocations
end

SelfTest.suite("vocations", { description = "vocations.xml, promotions, costs of the levels and gains" }, function(suite)
	suite:test("every vocation is found by id and by name", function(t)
		for name, id in pairs(VOCATION.ID) do
			local vocation = Vocation(id)
			t:truthy(vocation, name)
			t:equal(vocation:getId(), id, name)
			t:equal(Vocation(vocation:getName():upper()), vocation, name .. " in upper case")
			t:equal(Vocation(vocation:getName():lower()), vocation, name .. " in lower case")
		end
	end)

	suite:test("an unknown name is the vocation None", function(t)
		t:equal(Vocation("this vocation does not exist"):getId(), VOCATION.ID.NONE)
	end)

	suite:test("an unknown id is nil, with a warning", function(t)
		t:expectLog("[Vocations] Vocation 65000 not found")
		t:equal(Vocation(65000), nil)
	end)

	suite:test("a promotion and its base know each other", function(t)
		for name, id in pairs(VOCATION.ID) do
			local vocation = Vocation(id)
			local promotion = vocation:getPromotion()
			if promotion then
				t:equal(promotion:getDemotion(), vocation, name)
				t:equal(promotion:getPromotion(), nil, name .. " has only one promotion")
				t:equal(promotion:getBaseId(), vocation:getBaseId(), name)
				t:equal(vocation:getBaseId(), id, name)
			elseif id ~= VOCATION.ID.NONE then
				t:truthy(vocation:getDemotion(), name .. " is a promotion")
			end
		end
	end)

	suite:test("each skill level costs the multiplier times more", function(t)
		for _, vocation in ipairs(allVocations()) do
			for skill, tries in pairs(firstTries) do
				local where = string.format("%s, skill %d", vocation:getName(), skill)
				t:equal(vocation:getRequiredSkillTries(skill, 10), 0, where .. ", level 10")
				t:equal(vocation:getRequiredSkillTries(skill, 11), tries, where .. ", level 11")

				-- A high level gives the multiplier with precision, because its decimals were cut from a large number.
				local multiplier = (vocation:getRequiredSkillTries(skill, 40) / tries) ^ (1 / 29)
				for _, level in ipairs({ 12, 20, 30 }) do
					local expected = tries * multiplier ^ (level - 11)
					t:near(vocation:getRequiredSkillTries(skill, level), expected, 1 + expected * 0.01, where .. ", level " .. level)
				end
			end
		end
	end)

	suite:test("each magic level costs the multiplier times more", function(t)
		for _, vocation in ipairs(allVocations()) do
			local where = vocation:getName()
			t:equal(vocation:getRequiredManaSpent(0), 0, where)
			t:equal(vocation:getRequiredManaSpent(1), firstMana, where)
			local multiplier = vocation:getRequiredManaSpent(2) / firstMana
			local expected = firstMana * multiplier ^ 9
			t:near(vocation:getRequiredManaSpent(10), expected, 1 + expected * 0.01, where)
		end
	end)

	suite:test("a cost that does not fit is a level that cannot be reached", function(t)
		-- 1600 * multiplier ^ 65534 is over the limit of any multiplier that a game uses.
		for _, vocation in ipairs(allVocations()) do
			t:equal(vocation:getRequiredManaSpent(65535), 0, vocation:getName())
		end
	end)

	suite:test("the rates of the configuration change the attack and the regeneration", function(t)
		local attackRate = configManager.getFloat(configKeys.RATE_ATTACK_SPEED)
		local healthRate = configManager.getFloat(configKeys.RATE_HEALTH_REGEN)
		for _, vocation in ipairs(allVocations()) do
			local where = vocation:getName()
			t:near(vocation:getAttackSpeed(), vocation:getBaseAttackSpeed() / attackRate, 1, where)
			t:truthy(vocation:getHealthGainTicks() > 0, where)
			t:truthy(healthRate <= 0 or vocation:getHealthGainAmount() > 0, where)
		end
	end)

	suite:test("a player changes vocation", function(t)
		local player = t:player()
		for _, vocation in ipairs(allVocations()) do
			t:equal(player:setVocation(vocation), true)
			t:equal(player:getVocation(), vocation)
			t:equal(player:getMaxSoul(), vocation:getMaxSoul(), vocation:getName())
		end
		t:equal(player:setVocation("Knight"), true, "by name")
		t:equal(player:getVocation():getId(), VOCATION.ID.KNIGHT)
	end)

	suite:test("a player advances with the tries of the vocation", function(t)
		local player = t:player()
		player:setVocation(VOCATION.ID.KNIGHT)
		player:setSkillLevel(SKILL_SWORD, 10)

		-- The rates of the server multiply the tries, so one try at a time finds how many each one is worth.
		player:addSkillTries(SKILL_SWORD, 1)
		local required = player:getVocation():getRequiredSkillTries(SKILL_SWORD, 11)
		local rate = player:getSkillTries(SKILL_SWORD)
		if player:getSkillLevel(SKILL_SWORD) ~= 10 or rate < 1 then
			t:skip("the skill rate of this server is too high to count the tries")
		end
		local calls = math.ceil(required / rate)
		for _ = 2, calls - 1 do
			player:addSkillTries(SKILL_SWORD, 1)
		end
		t:equal(player:getSkillLevel(SKILL_SWORD), 10, "one step before")
		player:addSkillTries(SKILL_SWORD, 1)
		t:equal(player:getSkillLevel(SKILL_SWORD), 11)
	end)

	suite:test("a player gains health, mana and capacity with a level", function(t)
		for _, id in ipairs({ VOCATION.ID.KNIGHT, VOCATION.ID.SORCERER }) do
			local player = t:player()
			local vocation = Vocation(id)
			player:setVocation(id)
			player:setLevel(20)
			player:setMaxHealth(1000)
			player:setMaxMana(1000)
			local capacity = player:getCapacity()

			player:addExperience(Game.getExperienceForLevel(21) - Game.getExperienceForLevel(20))
			t:equal(player:getLevel(), 21)
			t:equal(player:getMaxHealth(), 1000 + vocation:getHealthGain(), vocation:getName())
			t:equal(player:getMaxMana(), 1000 + vocation:getManaGain(), vocation:getName())
			t:equal(player:getCapacity(), capacity + vocation:getCapacityGain(), vocation:getName())
		end
	end)
end)
