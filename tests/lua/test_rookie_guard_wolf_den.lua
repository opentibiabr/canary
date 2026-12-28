-- Run the den's real landing, corpse and boost callbacks in mission order.
local steps, uses = {}, {}
local function register(handlers)
	local event = {}
	function event:uid(id)
		handlers[id] = self
	end
	event.aid, event.id = event.uid, event.uid
	function event:register() end
	return event
end
function MoveEvent()
	return register(steps)
end
function Action()
	return register(uses)
end

local quest = { Mission06 = 1, PoacherCorpse = 2 }
Storage = { Quest = { U9_1 = { TheRookieGuard = quest } } }
function isTutorialNotificationDelayed()
	return true
end
local player = {}
local values, knives = { 2 }, 0
function player:getPlayer()
	return self
end
function player:getStorageValue(key)
	return values[key] or -1
end
function player:setStorageValue(key, value)
	values[key] = value
end
function player:sendTextMessage() end
function player:addItemEx(item)
	assert(item.id == 12672)
	knives = knives + 1
end
Game = {}
function Game.createItem(id)
	return {
		id = id,
		getArticle = function()
			return "a"
		end,
		getName = function()
			return "skinning knife"
		end,
	}
end

dofile("data-otservbr-global/scripts/quests/the_rookie_guard/mission06_run_like_wolf.lua")
steps[25025].onStepIn(player, { uid = 25025 })
assert(values[quest.Mission06] == 3)
for _ = 1, 2 do
	uses[40044].onUse(player, {
		getName = function()
			return "dead body"
		end,
	})
end
assert(knives == 1, "the landing must leave exactly one knife available from the poacher")

function player:getPosition()
	return { sendMagicEffect = function() end }
end
function player:getId()
	return 1
end
function addEvent() end
local speed
function Condition()
	return {
		setParameter = function() end,
		setFormula = function(_, a, b)
			-- ConditionSpeed::getFormulaValues uses base speed minus 40.
			speed = a * (110 - 40) + b
		end,
	}
end
function player:addCondition() end
values[quest.Mission06] = 4
steps[50334].onStepIn(player)
assert(values[quest.Mission06] == 5 and speed > 110, "the timed escape must speed the player up")
