-- Source-level integration checks and arithmetic examples, not native combat execution.
-- Run from the repository root: lua tests/lua/test_energy_ring_contract.lua
local function read(path)
	local file = assert(io.open(path, "rb"))
	local text = file:read("*a")
	file:close()
	return text
end
local game = read("src/game/game.cpp")
local start = assert(game:find("auto getManaCostPerDamage =", 1, true))
local finish = assert(game:find("bool failedManaBuffer", start, true))
local shield = game:sub(start, finish)
for _, required in ipairs({
	"target->getManaShield() == 0 && ring && ring->getID() == ITEM_ENERGY_RING_ACTIVATED",
	"target->getCondition(CONDITION_MANASHIELD, CONDITIONID_RING)",
	"return energyRingShield ? 2 : 1",
	"target->getMana() / manaCostPerDamage",
	"availableAbsorption = std::min(availableAbsorption, manaShieldCapacity)",
	"const int64_t currentDamage = static_cast<int64_t>(damage.primary.value) + damage.secondary.value",
	"std::clamp<int64_t>(currentDamage, 0,",
	"absorbedDamage = getAbsorbedDamage(manaCostPerDamage)",
	"const uint32_t manaDamage = static_cast<uint32_t>(absorbedDamage) * manaCostPerDamage",
	"drainConvertedMana(manaDamage, absorbedDamage)",
	"damage.primary.value -= absorbedDamage",
	"!target->hasCondition(CONDITION_MANASHIELD) || damage.primary.type == COMBAT_UNDEFINEDDAMAGE",
}) do
	assert(shield:find(required, 1, true), "missing energy-ring integration: " .. required)
end
assert(shield:find("executeManaChange", 1, true) < shield:find("manaShield -= absorbedDamage", 1, true), "hooks must precede shield-budget debit")
local movement = read("src/lua/creature/movement.cpp")
assert(movement:find("WornItemBonus::give(*player, item, slot, form)", 1, true))
local wornItemBonus = read("src/creatures/players/components/worn_item_bonus.cpp")
assert(wornItemBonus:find("const auto source = static_cast<ConditionId_t>(slot)", 1, true))
assert(wornItemBonus:find("conditions.startItemStates(source, abilities)", 1, true))
local itemStates = read("src/creatures/conditions/player_conditions.cpp")
assert(itemStates:find("start(CONDITION_MANASHIELD)", 1, true))
assert(itemStates:find(".source = source, .duration = -1", 1, true))
local items = read("data/items/items.xml")
local ring = assert(items:match('<item id="3088".-</item>'))
assert(ring:find('key="manashield" value="1"', 1, true))

local _, recalculations = shield:gsub("absorbedDamage = getAbsorbedDamage%(manaCostPerDamage%)", "")
assert(recalculations == 2, "revalidate the shield after mana-change hooks")
assert(game:find("firstDrain ? creditedDamage : 0", 1, true))
assert(game:find("std::min<uint32_t>(manaLoss, std::numeric_limits<int32_t>::max())", 1, true))

-- Budget examples: only fully funded damage can be absorbed; preserve an odd spare mana.
for _, case in ipairs({
	{ mana = 100, damage = 40, ratio = 2, absorbed = 40, cost = 80 },
	{ mana = 51, damage = 40, ratio = 2, absorbed = 25, cost = 50 },
	{ mana = 1, damage = 1, ratio = 2, absorbed = 0, cost = 0 },
	{ mana = 0, damage = 40, ratio = 2, absorbed = 0, cost = 0 },
	{ mana = 100, damage = 40, ratio = 1, absorbed = 40, cost = 40 },
	{ mana = 100, damage = 40, ratio = 1, capacity = 10, absorbed = 10, cost = 10 },
	{ mana = 4294967295, damage = 2147483647, ratio = 2, absorbed = 2147483647, cost = 4294967294 },
	{ mana = 4294967295, damage = 40, ratio = 1, capacity = 4000000000, absorbed = 40, cost = 40 },
	{ mana = 4294967295, damage = 4294967294, ratio = 1, absorbed = 2147483647, cost = 2147483647 },
}) do
	local absorbed = math.min(case.damage, math.floor(case.mana / case.ratio), case.capacity or math.huge, 2147483647)
	assert(absorbed == case.absorbed and absorbed * case.ratio == case.cost)
end
print("PASS: Energy Ring identity, 2:1 accounting, finite shield isolation, hook ordering and bounded arithmetic examples")
