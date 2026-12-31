-- The rules are in docs/systems/conditions.md.
--
-- A creature executes its conditions about once per second, but the end is a moment of the clock. A slow server can skip the last
-- hits of a short condition, so a test that counts hits gives them plenty of time with setTicks.

-- Creates a condition from a table with the names of the parameters, without "CONDITION_PARAM_".
local function newCondition(conditionType, parameters, source, subId)
	local condition = Condition(conditionType, source or CONDITIONID_COMBAT, subId or 0)
	for name, value in pairs(parameters or {}) do
		condition:setParameter(assert(_G["CONDITION_PARAM_" .. name], name), value)
	end
	return condition
end

-- Damage with a list of hits, one per second. The duration is a minute, whatever the number of hits is.
local function newHits(conditionType, rounds, value, parameters)
	local condition = newCondition(conditionType, parameters)
	condition:addDamage(rounds, 1000, value)
	condition:setTicks(60000)
	return condition
end

local function waitForHealth(t, creature, health)
	t:waitUntil("the health is " .. health, 15000, function()
		return creature:getHealth() == health
	end)
end

-- Waits until the health is another one, and returns it.
local function waitForChange(t, creature)
	local health = creature:getHealth()
	return t:waitUntil("the health changes", 15000, function()
		return creature:getHealth() ~= health and creature:getHealth()
	end)
end

local function waitForEnd(t, creature, conditionType)
	t:waitUntil("the condition ends", 15000, function()
		return not creature:getCondition(conditionType)
	end)
end

SelfTest.suite("conditions", { description = "damage, speed, looks and bonuses that last some time" }, function(suite)
	-- Damage

	suite:test("damage hits when it starts and then once per interval", { timeout = 60000 }, function(t)
		local monster = t:monster()
		local times = {}
		monster:registerEvent(t:creatureEvent("onHealthChange", function(_, _, ...)
			times[#times + 1] = systemTime()
			return ...
		end))
		local poison = newCondition(CONDITION_POISON)
		poison:addDamage(-1, 2000, -10)
		t:equal(monster:addCondition(poison), true)
		t:equal(monster:getHealth(), 990, "the first hit happens at once")
		t:waitForPace(times, 2000)
		t:equal(monster:getHealth(), 1000 - 10 * #times, "every hit is the same")
	end)

	suite:test("damage ends with its last hit", function(t)
		local monster = t:monster()
		monster:addCondition(newHits(CONDITION_POISON, 3, -10))
		waitForHealth(t, monster, 970)
		t:sleep(2500)
		t:equal(monster:getHealth(), 970, "there are only three hits")
	end)

	suite:test("delayed damage waits for the first interval", function(t)
		local monster = t:monster()
		monster:addCondition(newHits(CONDITION_FIRE, 2, -10, { DELAYED = true }))
		t:equal(monster:getHealth(), 1000, "no hit at the start")
		waitForHealth(t, monster, 980)
	end)

	suite:test("damage lasts the sum of its intervals", function(t)
		local monster = t:monster()
		local poison = newCondition(CONDITION_POISON)
		t:equal(poison:addDamage(2, 1000, -10), true)
		t:equal(poison:addDamage(1, 1500, -20), true)
		t:equal(poison:getTicks(), 3500)

		local startedAt = systemTime()
		monster:addCondition(poison)
		t:equal(monster:hasCondition(CONDITION_POISON), true)
		waitForEnd(t, monster, CONDITION_POISON)
		t:truthy(systemTime() - startedAt >= 3500, "it does not end earlier")
		t:equal(monster:hasCondition(CONDITION_POISON), false)
	end)

	suite:test("every damage type hurts", function(t)
		local monster = t:monster()
		local types = {
			CONDITION_POISON,
			CONDITION_FIRE,
			CONDITION_ENERGY,
			CONDITION_BLEEDING,
			CONDITION_DROWN,
			CONDITION_FREEZING,
			CONDITION_DAZZLED,
			CONDITION_CURSED,
		}
		for count, conditionType in ipairs(types) do
			local damage = newCondition(conditionType)
			damage:addDamage(1, 1000, -10)
			t:equal(monster:addCondition(damage), true, "type " .. conditionType)
			t:equal(monster:getHealth(), 1000 - 10 * count, "type " .. conditionType)
		end
	end)

	suite:test("a positive value heals", function(t)
		local monster = t:monster()
		monster:setHealth(500)
		monster:addCondition(newHits(CONDITION_BLEEDING, 2, 25))
		waitForHealth(t, monster, 550)
	end)

	suite:test("a generated list adds up to its total", function(t)
		-- The hits are 3, 2 and 1.
		local monster = t:monster()
		monster:addCondition(newCondition(CONDITION_POISON, { MINVALUE = 6, MAXVALUE = 6, STARTVALUE = 3, TICKINTERVAL = 1000 }))
		t:equal(monster:getHealth(), 997)
		monster:getCondition(CONDITION_POISON):setTicks(60000)
		waitForHealth(t, monster, 994)
		t:sleep(2500)
		t:equal(monster:getHealth(), 994, "there are no more hits")
	end)

	suite:test("a generated list has the documented size", function(t)
		-- One hit of each second, so the duration tells how many there are.
		for total, hits in pairs({ [20] = 9, [50] = 23 }) do
			local monster = t:monster()
			monster:addCondition(newCondition(CONDITION_POISON, { MINVALUE = total, MAXVALUE = total, STARTVALUE = 5, TICKINTERVAL = 1000 }))
			t:equal(monster:getCondition(CONDITION_POISON):getTicks(), hits * 1000, "a total of " .. total)
		end
	end)

	suite:test("more damage replaces less, and never the opposite", function(t)
		local monster = t:monster()
		local function add(rounds, value)
			local poison = newCondition(CONDITION_POISON, { DELAYED = true })
			poison:addDamage(rounds, 1000, value)
			monster:addCondition(poison)
			return monster:getCondition(CONDITION_POISON):getTicks()
		end
		t:equal(add(5, -10), 5000)
		t:equal(add(2, -10), 5000, "a total of 20 does not replace 50")
		t:equal(add(3, -100), 3000, "a total of 300 replaces 50")
	end)

	suite:test("permanent damage lasts until it is removed", function(t)
		local monster = t:monster()
		local poison = newCondition(CONDITION_POISON)
		poison:addDamage(-1, 1000, -10)
		t:equal(poison:getTicks(), -1)

		monster:addCondition(poison)
		t:waitUntil("the damage repeats", 15000, function()
			return monster:getHealth() <= 970
		end)
		t:equal(monster:removeCondition(CONDITION_POISON), true)

		local health = monster:getHealth()
		t:sleep(2500)
		t:equal(monster:getHealth(), health, "no hit after it was removed")
	end)

	suite:test("damage that its owner may not do is refused", function(t)
		local owner, target = t:monster(), t:monster()
		local fire = newCondition(CONDITION_FIRE, { OWNER = owner:getId() })
		fire:addDamage(2, 1000, -10)

		t:equal(target:addCondition(fire), false, "a monster does not hurt another one")
		t:equal(target:hasCondition(CONDITION_FIRE), false)
		t:equal(target:getHealth(), 1000)
	end)

	suite:test("damage kills", function(t)
		local monster = t:monster({ health = 15 })
		monster:addCondition(newHits(CONDITION_CURSED, 5, -10))
		t:waitForDeath(monster)
	end)

	-- Time

	suite:test("a plain state ends at its time", function(t)
		local monster = t:monster()
		local startedAt = systemTime()
		monster:addCondition(newCondition(CONDITION_DRUNK, { TICKS = 2000 }))
		t:equal(monster:hasCondition(CONDITION_DRUNK), true)
		waitForEnd(t, monster, CONDITION_DRUNK)
		t:truthy(systemTime() - startedAt >= 2000, "it does not end earlier")
	end)

	suite:test("a refresh cannot end earlier, except for haste", function(t)
		local monster = t:monster()
		for _, ticks in ipairs({ 60000, 5000 }) do
			monster:addCondition(newCondition(CONDITION_DRUNK, { TICKS = ticks }))
			monster:addCondition(newCondition(CONDITION_HASTE, { TICKS = ticks, SPEED = 20 }))
		end
		t:near(monster:getCondition(CONDITION_DRUNK):getTicks(), 60000, 2000)
		t:near(monster:getCondition(CONDITION_HASTE):getTicks(), 5000, 2000)
	end)

	suite:test("a permanent state stays permanent", function(t)
		local monster = t:monster()
		monster:addCondition(newCondition(CONDITION_DRUNK, { TICKS = -1 }))
		monster:addCondition(newCondition(CONDITION_DRUNK, { TICKS = 1000 }))
		t:sleep(2500)
		t:equal(monster:hasCondition(CONDITION_DRUNK), true)
		t:equal(monster:getCondition(CONDITION_DRUNK):getTicks(), -1)
	end)

	-- Identity

	suite:test("another sub id or source is another condition", function(t)
		local monster = t:monster()
		local function add(source, subId)
			monster:addCondition(newCondition(CONDITION_HASTE, { TICKS = -1, SPEED = 10 }, source, subId))
		end
		local speed = monster:getSpeed()
		add(CONDITIONID_COMBAT, 0)
		add(CONDITIONID_COMBAT, 7)
		add(CONDITIONID_HEAD, 0)
		add(CONDITIONID_HEAD, 0)
		t:equal(monster:getSpeed(), speed + 30, "the fourth one only refreshes the third")
		t:equal(monster:hasCondition(CONDITION_HASTE, 7), true)
		t:equal(monster:hasCondition(CONDITION_HASTE, 8), false)

		monster:removeCondition(CONDITION_HASTE, CONDITIONID_COMBAT, 7)
		t:equal(monster:getSpeed(), speed + 20)
		monster:removeCondition(CONDITION_HASTE, CONDITIONID_COMBAT)
		t:equal(monster:getSpeed(), speed + 10)
		monster:removeCondition(CONDITION_HASTE, CONDITIONID_HEAD)
		t:equal(monster:getSpeed(), speed)
	end)

	suite:test("the creature receives a copy", function(t)
		local first, second = t:monster(), t:monster()
		local drunk = newCondition(CONDITION_DRUNK, { TICKS = 60000 })
		first:addCondition(drunk)
		drunk:setTicks(30000)
		second:addCondition(drunk)
		t:near(first:getCondition(CONDITION_DRUNK):getTicks(), 60000, 2000)
		t:near(second:getCondition(CONDITION_DRUNK):getTicks(), 30000, 2000)

		local copy = drunk:clone()
		copy:setTicks(1000)
		t:equal(drunk:getTicks(), 30000)
		t:equal(copy:getType(), CONDITION_DRUNK)
	end)

	suite:test("scripts read what they created", function(t)
		local burn = newCondition(CONDITION_FIRE, { BUFF_SPELL = true }, CONDITIONID_HEAD, 3)
		t:equal(burn:getType(), CONDITION_FIRE)
		t:equal(burn:getId(), CONDITIONID_HEAD)
		t:equal(burn:getSubId(), 3)
		t:contains(burn:getIcons(), "Burn")
		t:contains(burn:getIcons(), "PartyBuff")
		t:equal(burn:setFormula(1, 0, 1, 0), nil, "only a speed has a formula")
		t:equal(newCondition(CONDITION_DRUNK):addDamage(1, 1000, -1), nil, "only damage has hits")
	end)

	-- Speed

	suite:test("haste and paralysis change the speed and give it back", function(t)
		for _, amount in ipairs({ 50, -50 }) do
			local monster = t:monster()
			local conditionType = amount > 0 and CONDITION_HASTE or CONDITION_PARALYZE
			local speed = monster:getSpeed()
			monster:addCondition(newCondition(conditionType, { TICKS = 1500, SPEED = amount }))
			t:equal(monster:getSpeed(), speed + amount)
			waitForEnd(t, monster, conditionType)
			t:equal(monster:getSpeed(), speed)
		end
	end)

	suite:test("haste and paralysis of a player remove each other", function(t)
		local player = t:player()
		local speed = player:getSpeed()
		player:addCondition(newCondition(CONDITION_HASTE, { TICKS = 60000, SPEED = 50 }))
		player:addCondition(newCondition(CONDITION_PARALYZE, { TICKS = 60000, SPEED = -30 }))
		t:equal(player:hasCondition(CONDITION_HASTE), false)
		t:equal(player:getSpeed(), speed - 30)

		player:addCondition(newCondition(CONDITION_HASTE, { TICKS = 60000, SPEED = 50 }))
		t:equal(player:hasCondition(CONDITION_PARALYZE), false)
		t:equal(player:getSpeed(), speed + 50)
	end)

	suite:test("the speed formula starts from the base speed", function(t)
		local monster = t:monster()
		local base = monster:getBaseSpeed()
		local haste = newCondition(CONDITION_HASTE, { TICKS = 60000 })
		t:equal(haste:setFormula(1, 100, 1, 100), true)
		monster:addCondition(haste)
		t:equal(monster:getSpeed(), base - 40 + 100)
	end)

	suite:test("a paralysis leaves a speed of 40", function(t)
		local monster = t:monster()
		local paralysis = newCondition(CONDITION_PARALYZE, { TICKS = 60000 })
		paralysis:setFormula(0, 0, 0, 0)
		monster:addCondition(paralysis)
		t:equal(monster:getSpeed(), 40)
	end)

	-- Looks

	suite:test("an outfit ends with the condition", function(t)
		local monster = t:monster()
		local look = monster:getOutfit().lookType
		local outfit = newCondition(CONDITION_OUTFIT, { TICKS = 1500 })
		t:equal(outfit:setOutfit({ lookType = 21 }), true)
		monster:addCondition(outfit)
		t:equal(monster:getOutfit().lookType, 21)
		waitForEnd(t, monster, CONDITION_OUTFIT)
		t:equal(monster:getOutfit().lookType, look)
	end)

	suite:test("an invisible creature is not seen", function(t)
		local watcher, hidden = t:monster(), t:monster()
		t:equal(watcher:canSeeCreature(hidden), true)
		hidden:addCondition(newCondition(CONDITION_INVISIBLE, { TICKS = 1500 }))
		t:equal(watcher:canSeeCreature(hidden), false)
		waitForEnd(t, hidden, CONDITION_INVISIBLE)
		t:equal(watcher:canSeeCreature(hidden), true)
	end)

	suite:test("a light gets weaker and leaves", function(t)
		local monster = t:monster()
		local level, color = monster:getLight()
		-- It loses one level per second.
		monster:addCondition(newCondition(CONDITION_LIGHT, { TICKS = 60000, LIGHT_LEVEL = 60, LIGHT_COLOR = 215 }))
		local newLevel, newColor = monster:getLight()
		t:equal(newLevel, 60)
		t:equal(newColor, 215)
		t:waitUntil("the light loses a level", 15000, function()
			return monster:getLight() < 60
		end)

		monster:removeCondition(CONDITION_LIGHT)
		newLevel, newColor = monster:getLight()
		t:equal(newLevel, level)
		t:equal(newColor, color)
	end)

	-- Life

	suite:test("regeneration restores health until it is removed", function(t)
		local monster = t:monster()
		monster:setHealth(500)
		monster:addCondition(newCondition(CONDITION_REGENERATION, { TICKS = -1, HEALTHGAIN = 20, HEALTHTICKS = 1000 }))
		t:equal(monster:getHealth(), 500, "nothing at the start")
		t:equal(waitForChange(t, monster), 520, "the first gain")
		t:equal(waitForChange(t, monster), 540, "the second gain")

		monster:removeCondition(CONDITION_REGENERATION)
		local health = monster:getHealth()
		t:sleep(2500)
		t:equal(monster:getHealth(), health)
	end)

	-- Attributes

	suite:test("absorb changes the damage of its type", function(t)
		local function hurt(parameters)
			local monster = t:monster()
			parameters.TICKS = 60000
			monster:addCondition(newCondition(CONDITION_ATTRIBUTES, parameters))
			doTargetCombatHealth(0, monster, COMBAT_FIREDAMAGE, -100, -100)
			local withCondition = 1000 - monster:getHealth()
			monster:removeCondition(CONDITION_ATTRIBUTES)
			monster:setHealth(1000)
			doTargetCombatHealth(0, monster, COMBAT_FIREDAMAGE, -100, -100)
			t:equal(1000 - monster:getHealth(), 100, "without the condition")
			return withCondition
		end
		t:equal(hurt({ ABSORB_FIREPERCENT = 25 }), 75)
		t:equal(hurt({ ABSORB_ICEPERCENT = 25 }), 100, "another type of damage")
	end)

	suite:test("skill bonuses of a player add up and leave", function(t)
		local player = t:player()
		player:setSkillLevel(SKILL_SWORD, 50)
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, { TICKS = -1, SKILL_SWORD = 7 }, CONDITIONID_COMBAT, 1))
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, { TICKS = -1, SKILL_MELEE = 5 }, CONDITIONID_COMBAT, 2))
		t:equal(player:getEffectiveSkillLevel(SKILL_SWORD), 62)
		t:equal(player:getSkillLevel(SKILL_SWORD), 50, "the trained level does not change")

		player:removeCondition(CONDITION_ATTRIBUTES, CONDITIONID_COMBAT, 1)
		t:equal(player:getEffectiveSkillLevel(SKILL_SWORD), 55)
		player:removeCondition(CONDITION_ATTRIBUTES, CONDITIONID_COMBAT, 2)
		t:equal(player:getEffectiveSkillLevel(SKILL_SWORD), 50)
	end)

	suite:test("a percent bonus drops the decimals and wins over a fixed one", function(t)
		local player = t:player()
		player:setSkillLevel(SKILL_DISTANCE, 50)
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, { TICKS = -1, SKILL_DISTANCE = 30, SKILL_DISTANCEPERCENT = 206 }))
		-- 50 * 1.06 is a little below 53 with the precision of the server.
		t:equal(player:getEffectiveSkillLevel(SKILL_DISTANCE), 50 + 52)
		player:removeCondition(CONDITION_ATTRIBUTES)
		t:equal(player:getEffectiveSkillLevel(SKILL_DISTANCE), 50)
	end)

	suite:test("a refresh of attributes replaces the values", function(t)
		local player = t:player()
		player:setSkillLevel(SKILL_AXE, 50)
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, { TICKS = 10000, SKILL_AXE = 10 }))
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, { TICKS = 60000, SKILL_AXE = 4 }))
		t:equal(player:getEffectiveSkillLevel(SKILL_AXE), 54)
		player:removeCondition(CONDITION_ATTRIBUTES)
		t:equal(player:getEffectiveSkillLevel(SKILL_AXE), 50)
	end)

	suite:test("bonuses of health, mana and magic level leave", function(t)
		local player = t:player()
		player:setMaxHealth(1000)
		player:setMaxMana(500)
		player:setMagicLevel(10)
		player:addCondition(newCondition(CONDITION_ATTRIBUTES, {
			TICKS = -1,
			STAT_MAXHITPOINTSPERCENT = 120,
			STAT_MAXMANAPOINTS = 70,
			STAT_MAGICPOINTS = 3,
		}))
		t:equal(player:getMaxHealth(), 1200)
		t:equal(player:getMaxMana(), 570)
		t:equal(player:getMagicLevel(), 13)

		player:removeCondition(CONDITION_ATTRIBUTES)
		t:equal(player:getMaxHealth(), 1000)
		t:equal(player:getMaxMana(), 500)
		t:equal(player:getMagicLevel(), 10)
	end)

	suite:test("spell cooldowns are kept apart by the spell", function(t)
		local player = t:player()
		player:addCondition(newCondition(CONDITION_SPELLCOOLDOWN, { TICKS = 60000 }, CONDITIONID_DEFAULT, 1))
		player:addCondition(newCondition(CONDITION_SPELLCOOLDOWN, { TICKS = 60000 }, CONDITIONID_DEFAULT, 2))
		player:removeCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_DEFAULT, 1)
		t:equal(player:hasCondition(CONDITION_SPELLCOOLDOWN, 1), false)
		t:equal(player:hasCondition(CONDITION_SPELLCOOLDOWN, 2), true)
	end)
end)
