-- The rules are in docs/systems/vocations.md. The values are free to change in vocations.xml, so the tests read that file.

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

-- The attributes of each vocation of the file, by id, and in "skills" the multiplier of each skill. The server uses its own value for
-- what the file does not have.
local function readVocations(t)
	local text = SelfTest.readXml(CORE_DIRECTORY .. "/XML/vocations.xml")
	t:truthy(text, "vocations.xml")
	local vocations = {}
	local vocation
	for element, attributes in SelfTest.eachElement(text) do
		if element == "vocation" then
			vocation = attributes
			vocation.skills = {}
			vocations[tonumber(vocation.id)] = vocation
		elseif element == "skill" then
			vocation.skills[tonumber(attributes.id)] = tonumber(attributes.multiplier)
		end
	end
	for name, id in pairs(VOCATION.ID) do
		t:truthy(vocations[id], name .. " is in vocations.xml")
	end
	return vocations
end

-- A cost next to the limit of 2 ^ 64 or above it has a test of its own.
local function checkCost(t, cost, expected, where)
	if expected < 2 ^ 63 then
		t:near(cost, expected, 1 + expected * 0.001, where)
	end
end

local function allVocations()
	local vocations = {}
	for _, id in pairs(VOCATION.ID) do
		vocations[#vocations + 1] = Vocation(id)
	end
	return vocations
end

-- How many tries the server gives for one, which the configuration says and not the player.
local function getSkillRate(player, level)
	local rate = configManager.getNumber(configKeys.RATE_SKILL)
	for _, stage in ipairs(configManager.getBoolean(configKeys.RATE_USE_STAGES) and skillsStages or {}) do
		if level >= stage.minlevel and level <= (stage.maxlevel or level) then
			rate = stage.multiplier
			break
		end
	end
	rate = rate * SCHEDULE_SKILL_RATE / 100
	if configManager.getBoolean(configKeys.VIP_SYSTEM_ENABLED) and player:isVip() then
		rate = rate + rate * (math.min(configManager.getNumber(configKeys.VIP_BONUS_SKILL), 100) / 100)
	end
	return math.floor(rate)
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
		local file = readVocations(t)
		for _, vocation in ipairs(allVocations()) do
			for skill, tries in pairs(firstTries) do
				local where = string.format("%s, skill %d", vocation:getName(), skill)
				t:equal(vocation:getRequiredSkillTries(skill, 10), 0, where .. ", level 10")
				t:equal(vocation:getRequiredSkillTries(skill, 11), tries, where .. ", level 11")

				local multiplier = file[vocation:getId()].skills[skill]
				for _, level in ipairs(multiplier and { 12, 20, 30 } or {}) do
					local expected = tries * multiplier ^ (level - 11)
					checkCost(t, vocation:getRequiredSkillTries(skill, level), expected, where .. ", level " .. level)
				end
			end
		end
	end)

	suite:test("each magic level costs the multiplier times more", function(t)
		local file = readVocations(t)
		for _, vocation in ipairs(allVocations()) do
			local where = vocation:getName()
			t:equal(vocation:getRequiredManaSpent(0), 0, where)
			t:equal(vocation:getRequiredManaSpent(1), firstMana, where)
			local multiplier = tonumber(file[vocation:getId()].manamultiplier)
			for _, level in ipairs(multiplier and { 2, 10 } or {}) do
				local expected = firstMana * multiplier ^ (level - 1)
				checkCost(t, vocation:getRequiredManaSpent(level), expected, where .. ", level " .. level)
			end
		end
	end)

	suite:test("a cost that does not fit is a level that cannot be reached", function(t)
		-- The limit is 2 ^ 64. The server keeps fewer digits of the multiplier, so a cost next to the limit can be on any side of it.
		local file = readVocations(t)
		for _, vocation in ipairs(allVocations()) do
			local multiplier = tonumber(file[vocation:getId()].manamultiplier)
			if multiplier and firstMana * multiplier ^ 65534 > 2 ^ 65 then
				t:equal(vocation:getRequiredManaSpent(65535), 0, vocation:getName())
			end
		end
	end)

	suite:test("the rates of the configuration change the attack and the regeneration", function(t)
		-- A higher rate makes a time shorter and an amount larger. The CI has other rates than 1, which would hide a mistake.
		local times = {
			attackspeed = { "getAttackSpeed", configKeys.RATE_ATTACK_SPEED },
			gainhpticks = { "getHealthGainTicks", configKeys.RATE_HEALTH_REGEN_SPEED },
			gainmanaticks = { "getManaGainTicks", configKeys.RATE_MANA_REGEN_SPEED },
			gainsoulticks = { "getSoulGainTicks", configKeys.RATE_SOUL_REGEN_SPEED },
		}
		local amounts = {
			gainhpamount = { "getHealthGainAmount", configKeys.RATE_HEALTH_REGEN },
			gainmanaamount = { "getManaGainAmount", configKeys.RATE_MANA_REGEN },
		}
		local file = readVocations(t)
		for _, vocation in ipairs(allVocations()) do
			local function check(attribute, getter, factor)
				local value = tonumber(file[vocation:getId()][attribute])
				if value then
					-- The server calculates with fewer digits, and what does not fit in 32 bits becomes 0. The last
					-- 128 values are also rounded to 2^32.
					local expected = value * factor
					expected = expected < 2 ^ 32 - 128 and expected or 0
					t:near(vocation[getter](vocation), expected, 1 + expected * 0.000001, vocation:getName() .. ", " .. attribute)
				end
			end
			for attribute, row in pairs(times) do
				local rate = configManager.getFloat(row[2], false)
				check(attribute, row[1], rate > 0 and 1 / rate or 0)
			end
			for attribute, row in pairs(amounts) do
				check(attribute, row[1], math.max(configManager.getFloat(row[2], false), 0))
			end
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

		local required = player:getVocation():getRequiredSkillTries(SKILL_SWORD, 11)
		local rate = getSkillRate(player, 10)
		if rate < 1 or rate >= required then
			t:skip("the skill rate of this server is too low or too high to count the tries")
		end
		player:addSkillTries(SKILL_SWORD, 1)
		t:equal(player:getSkillTries(SKILL_SWORD), rate, "one try with the rate of the server")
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
