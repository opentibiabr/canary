local raxias = {
	position = Position(33464, 32157, 7),
	fromPos = Position(33454, 32151, 8),
	toPos = Position(33477, 32171, 8),
	storage = Storage.Quest.U11_80.TheSecretLibrary.SmallIslands.RaxiasTimer,
	exit = Position(33462, 32159, 7),
	toPosition = Position(33466, 32156, 8),
	bossName = "Raxias",
	bossPos = Position(33466, 32161, 8),
}

local turtle = {
	fromPosition = Position(32460, 32928, 7),
	toPosition = Position(32316, 32701, 7),
	storageTimer = Storage.Quest.U11_80.TheSecretLibrary.SmallIslands.Turtle,
}

local svargrond = {
	fromPosition = Position(32119, 31734, 7),
	toPosition = Position(32127, 31665, 7),
}

local secondsToDefeat = 10 * 60
local secondsToFightAgain = 20 * 60 * 60
local defaultMessage = "You have ten minutes to kill and loot this monster, else you will lose that chance and will be kicked out."

local function isInLair(creature)
	return creature:getPosition():isInRange(raxias.fromPos, raxias.toPos)
end

local function resetLair()
	local inLair = {}
	for _, creature in ipairs(Game.getSpectators(raxias.bossPos, false, false, 12, 12, 12, 12)) do
		if isInLair(creature) then
			if creature:isPlayer() then
				return false
			end
			table.insert(inLair, creature)
		end
	end

	for _, creature in ipairs(inLair) do
		creature:remove()
	end

	return true
end

local function startBattle(pid, position, b_name, middle)
	local player = Player(pid)

	if player then
		player:teleportTo(position)
		player:getPosition():sendMagicEffect(CONST_ME_TELEPORT)
		player:say(defaultMessage, TALKTYPE_MONSTER_SAY)
		local monster = Game.createMonster(b_name, middle)
	end
end

local function expelFromLair(pid)
	local player = Player(pid)
	if player and isInLair(player) then
		player:teleportTo(raxias.exit)
	end
end

local movements_isle_stepIn = MoveEvent()

function movements_isle_stepIn.onStepIn(creature, item, position, fromPosition)
	if not creature:isPlayer() then
		return false
	end

	local player = Player(creature:getId())
	-- The portal and the ground under it both have the action id: the first of the two has moved the player on.
	if player:getPosition() ~= position then
		return true
	end

	if position == turtle.fromPosition then
		if Game.getStorageValue(turtle.storageTimer) > os.time() then
			player:teleportTo(turtle.toPosition)
		else
			player:say("The turtle is hungry... You must feed it.", TALKTYPE_MONSTER_SAY)
			player:teleportTo(fromPosition, true)
		end
		player:getPosition():sendMagicEffect(CONST_ME_TELEPORT)
	elseif position == svargrond.fromPosition then
		player:teleportTo(svargrond.toPosition)
		player:getPosition():sendMagicEffect(CONST_ME_TELEPORT)
	elseif position == raxias.position then
		if resetLair() then
			if player:getStorageValue(raxias.storage) < os.time() then
				startBattle(player:getId(), raxias.toPosition, raxias.bossName, raxias.bossPos)
				player:setStorageValue(raxias.storage, os.time() + secondsToFightAgain)
				raxias.fighter = player:getGuid()
				addEvent(expelFromLair, secondsToDefeat * 1000, player:getId())
			else
				player:sendCancelMessage("You are still exhausted from your last battle.")
				player:teleportTo(fromPosition, true)
			end
		else
			player:sendTextMessage(MESSAGE_EVENT_ADVANCE, "You must wait. Someone is challenging " .. raxias.bossName .. " now.")
			player:teleportTo(fromPosition, true)
		end
	end

	return true
end

movements_isle_stepIn:aid(4935)
movements_isle_stepIn:register()

-- The timer of a fight finds only a player who is online when it runs out. Who logged out in the lair and comes back
-- after that, or while another player fights there, is sent out.
local raxiasLairLogin = CreatureEvent("RaxiasLairLogin")

function raxiasLairLogin.onLogin(player)
	local fightStart = player:getStorageValue(raxias.storage) - secondsToFightAgain
	if raxias.fighter ~= player:getGuid() or fightStart + secondsToDefeat <= os.time() then
		expelFromLair(player:getId())
	end
	return true
end

raxiasLairLogin:register()

-- The lair under the isle, where the main map has solid rock.
local raxiasLair = GlobalEvent("RaxiasLair")

function raxiasLair.onStartup()
	Game.loadMap(DATA_DIRECTORY .. "/world/quest/the_secret_library/raxias_lair.otbm")
	return true
end

raxiasLair:register()

-- The only way off the isle.
local energyShrine = Action()

function energyShrine.onUse(player, item, fromPosition, target, toPosition, isHotkey)
	player:teleportTo(Position(32360, 31782, 7))
	player:getPosition():sendMagicEffect(CONST_ME_ENERGYHIT)
	return true
end

energyShrine:id(28703, 28704, 28705, 28706)
energyShrine:register()
