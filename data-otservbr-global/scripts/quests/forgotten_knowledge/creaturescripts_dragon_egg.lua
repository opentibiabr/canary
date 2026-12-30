local function revertHorror()
	local melting = Tile(Position(32267, 31071, 14)):getTopCreature()
	local diference, pos, monster = 0, 0, false
	local specs, spec = Game.getSpectators(Position(32269, 31091, 14), false, false, 12, 12, 12, 12)
	for i = 1, #specs do
		spec = specs[i]
		if spec:isMonster() and spec:getName():lower() == "melting frozen horror" then
			health = spec:getHealth()
			pos = spec:getPosition()
			spec:teleportTo(Position(32267, 31071, 14))
			diference = melting:getHealth() - health
			melting:addHealth(-diference)
			melting:teleportTo(pos)
			monster = true
		end
	end
	if not monster then
		if melting then
			melting:remove()
		end
	end
end

local function changeHorror()
	local meltingTile = Tile(Position(32267, 31071, 14))
	if not meltingTile then
		logger.error("Tile not exist on position '{}'", Position(32267, 31071, 14):toString())
		return
	end

	local meltingCreature = meltingTile:getTopCreature()
	if not meltingCreature then
		return
	end

	local pos = 0
	local swapped = false
	local specs, spec = Game.getSpectators(Position(32269, 31091, 14), false, false, 12, 12, 12, 12)
	for i = 1, #specs do
		spec = specs[i]
		if spec:isMonster() and spec:getName():lower() == "solid frozen horror" then
			pos = spec:getPosition()
			spec:teleportTo(Position(32267, 31071, 14))
			meltingCreature:teleportTo(pos)
			swapped = true
		end
	end
	-- An eruption while the horrors are swapped must not plan a second return, which would remove the boss
	if swapped then
		addEvent(revertHorror, 20 * 1000)
	end
end

local dragonEggPrepareDeath = CreatureEvent("DragonEggPrepareDeath")
function dragonEggPrepareDeath.onPrepareDeath(creature, lastHitKiller, mostDamageKiller)
	if not creature:getName():lower() == "dragon egg" and creature:isMonster() then
		return true
	end
	creature:addHealth(1, false)
	return true
end

dragonEggPrepareDeath:register()

local dragonEggHealthChange = CreatureEvent("DragonEggHealthChange")
function dragonEggHealthChange.onHealthChange(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
	if creature:getName():lower() == "dragon egg" then
		if primaryType == COMBAT_HEALING then
			doTargetCombatHealth(0, creature, COMBAT_ICEDAMAGE, -primaryDamage, -primaryDamage, CONST_ME_MAGIC_GREEN)
			return 0, primaryType, 0, secondaryType
		end
		if primaryType == COMBAT_FIREDAMAGE then
			-- With an attacker, the fire healing of the monster was already applied before this event
			if not attacker then
				creature:addHealth(primaryDamage, true)
			end
			if creature:getHealth() == creature:getMaxHealth() then
				creature:say("The egg sends out a fiery eruption!\n Weakening the frozen horror significantly!", TALKTYPE_MONSTER_SAY)
				doTargetCombatHealth(0, creature, COMBAT_ICEDAMAGE, -4500, -4500, CONST_ME_MAGIC_GREEN)
				changeHorror()
			end
			return 0, primaryType, 0, secondaryType
		end
	end
	return primaryDamage, primaryType, secondaryDamage, secondaryType
end

dragonEggHealthChange:register()
