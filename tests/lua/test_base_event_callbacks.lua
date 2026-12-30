-- The base scripts of data/scripts/eventcallbacks: what they register, in which order, and the values they return.
-- Run from the repository root with: lua tests/lua/test_base_event_callbacks.lua

local FOLDER = "data/scripts/eventcallbacks/"
local failures, passed = {}, 0

local function test(name, fn)
	local ok, message = pcall(fn)
	if ok then
		passed = passed + 1
	else
		table.insert(failures, name .. ": " .. tostring(message))
	end
end

local function equal(expected, actual, message)
	if expected ~= actual then
		error(string.format("%s: expected %s, got %s", message or "value", tostring(expected), tostring(actual)), 2)
	end
end

local function near(expected, actual, message)
	if math.abs(expected - actual) > 1e-6 then
		error(string.format("%s: expected %s, got %s", message or "value", tostring(expected), tostring(actual)), 2)
	end
end

-- What the scripts need while they load.
RETURNVALUE_NOERROR = 0
RETURNVALUE_NOTPOSSIBLE = 1
RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER = 28
RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE = 29
IMMOVABLE_ACTION_ID = 100
CONTAINER_POSITION = 0xFFFF
SKILL_MAGLEVEL = 13
SCHEDULE_SKILL_RATE = 100
PARTY_PROTECTION = 1
ADVANCED_SECURE_MODE = 1
APPLY_SKILL_MULTIPLIER = true
CONDITION_PARAM_SOULTICKS = 1
_G.OnExerciseTraining, _G.NextUseStaminaTime, _G.NextUseXpStamina, _G.NextUseConcoctionTime = {}, {}, {}, {}

function table.contains(list, value)
	for _, entry in pairs(list) do
		if entry == value then
			return true
		end
	end
	return false
end

function Condition()
	return { setTicks = function() end, setParameter = function() end }
end

local settings = {}
configKeys = setmetatable({}, {
	__index = function(_, key)
		return key
	end,
})
configManager = {
	getBoolean = function(key)
		return settings[key] or false
	end,
	getNumber = function(key)
		return settings[key] or 0
	end,
}

local registered
function EventCallback(name)
	local callback = { name = name, order = 0 }
	function callback:priority(value)
		assert(not self.done, "the priority must be set before register")
		self.order = value
	end
	function callback:register()
		self.done = true
		table.insert(registered, self)
	end
	return callback
end

local function load(file, event)
	registered = {}
	dofile(FOLDER .. file)
	equal(1, #registered, file .. " registrations")
	assert(registered[1][event], file .. " has no " .. event)
	return registered[1][event], registered[1]
end

test("the base scripts keep their place in the order", function()
	local first = {
		["creature/on_change_outfit.lua"] = "creatureOnChangeOutfit",
		["creature/on_target_combat.lua"] = "creatureOnTargetCombat",
		["party/on_disband.lua"] = "partyOnDisband",
		["party/on_join.lua"] = "partyOnJoin",
		["party/on_leave.lua"] = "partyOnLeave",
		["party/on_share_experience.lua"] = "partyOnShareExperience",
		["player/on_calculate_experience.lua"] = "playerOnCalculateExperience",
		["player/on_change_zone.lua"] = "playerOnChangeZone",
		["player/on_gain_skill_tries.lua"] = "playerOnGainSkillTries",
		["player/on_item_moved.lua"] = "playerOnItemMoved",
		["player/on_look_in_battle_list.lua"] = "playerOnLookInBattleList",
		["player/on_move_creature.lua"] = "playerOnMoveCreature",
		["player/on_report_bug.lua"] = "playerOnReportBug",
		["player/on_report_rule_violation.lua"] = "playerOnReportRuleViolation",
		["player/on_trade_request.lua"] = "playerOnTradeRequest",
		["player/on_turn.lua"] = "playerOnTurn",
	}
	for file, event in pairs(first) do
		local _, callback = load(file, event)
		equal(100, callback.order, file)
	end
	local _, moveItem = load("player/on_move_item.lua", "playerOnMoveItem")
	equal(-100, moveItem.order, "player/on_move_item.lua")
end)

test("the shared experience follows the vocations of the party", function()
	local share = load("party/on_share_experience.lua", "partyOnShareExperience")
	for vocations, expected in pairs({ [1] = 40, [2] = 45, [3] = 57, [4] = 67 }) do
		local party = {
			getUniqueVocationsCount = function()
				return vocations
			end,
			getMemberCount = function()
				return 2
			end,
		}
		equal(expected, share(party, 100), vocations .. " vocations")
	end
end)

local function fighter(kind, values)
	values = values or {}
	return {
		isPlayer = function()
			return kind == "player"
		end,
		isMonster = function()
			return kind == "monster"
		end,
		getMaster = function()
			return values.master
		end,
		getParty = function()
			return values.party
		end,
		hasSecureMode = function()
			return values.secure or false
		end,
		addEventStamina = function(self)
			self.trained = true
		end,
	}
end

test("a refused attack says why", function()
	local attack = load("creature/on_target_combat.lua", "creatureOnTargetCombat")
	IsRetroPVP = function()
		return false
	end
	IsExpertPVP = IsRetroPVP

	equal(true, attack(nil, fighter("player")), "no attacker")

	local owner = fighter("player")
	equal(RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE, attack(owner, fighter("monster", { master = owner })), "own summon")
	equal(RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE, attack(fighter("monster", { master = owner }), owner), "own master")

	local party = {}
	equal(RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER, attack(fighter("player", { party = party }), fighter("player", { party = party })), "same party")
	equal(RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER, attack(fighter("player", { secure = true }), fighter("player")), "secure mode")

	local hunter = fighter("player")
	equal(true, attack(hunter, fighter("monster")), "monster")
	equal(true, hunter.trained, "stamina event")
end)

test("the rates are applied to the experience", function()
	local calculate = load("player/on_calculate_experience.lua", "playerOnCalculateExperience")
	equal(100, calculate({}, nil, 100, 100), "without a target")

	Game = {
		getBoostedCreature = function()
			return "Rat"
		end,
	}
	Concoction = { experienceTick = function() end }
	local player = {
		getId = function()
			return 1
		end,
		getSoul = function()
			return 100
		end,
		getVocation = function()
			return {
				getMaxSoul = function()
					return 100
				end,
			}
		end,
		getXpBoostTime = function()
			return 0
		end,
		getFinalLowLevelBonus = function()
			return 50
		end,
		getFinalBaseRateExperience = function()
			return 3
		end,
	}
	local function monster(name)
		return {
			isPlayer = function()
				return false
			end,
			getName = function()
				return name
			end,
		}
	end
	near(100 * 1.5 * 3, calculate(player, monster("Demon"), 100, 100), "common monster")
	near(200 * 1.5 * 3, calculate(player, monster("Rat"), 100, 100), "boosted monster")
end)

test("the rates are applied to the skill tries", function()
	local gain = load("player/on_gain_skill_tries.lua", "playerOnGainSkillTries")
	local limited = false
	IsRunningGlobalDatapack = function()
		return true
	end
	isSkillGrowthLimited = function()
		return limited
	end
	getRateFromTable = function(_, _, rate)
		return rate
	end
	settings = { RATE_SKILL = 4, RATE_MAGIC = 2 }
	local player = {
		getSkillLevel = function()
			return 10
		end,
		getBaseMagicLevel = function()
			return 1
		end,
	}
	equal(20, gain(player, 1, 5), "skill")
	equal(10, gain(player, SKILL_MAGLEVEL, 5), "magic level")
	limited = true
	equal(0, gain(player, 1, 5), "limited skill")
	settings = {}
end)

test("some items cannot be traded", function()
	local trade = load("player/on_trade_request.lua", "playerOnTradeRequest")
	local function item(id, action)
		return {
			itemid = id,
			getActionId = function()
				return action or 0
			end,
		}
	end
	equal(false, trade({}, {}, item(28552)), "store item")
	equal(false, trade({}, {}, item(3031, IMMOVABLE_ACTION_ID)), "fixed item")
	equal(true, trade({}, {}, item(3031)), "common item")
end)

for _, failure in ipairs(failures) do
	print("FAIL " .. failure)
end
print(string.format("%d passed, %d failed", passed, #failures))
if #failures > 0 then
	os.exit(1)
end
