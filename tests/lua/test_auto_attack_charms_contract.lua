-- Source-level integration checks, not native combat execution.
-- Run from the repository root: lua tests/lua/test_auto_attack_charms_contract.lua
local function read(path)
	local file = assert(io.open(path, "r"))
	local text = file:read("*a")
	file:close()
	return text
end

local combat = read("src/creatures/combat/combat.cpp")
local start = assert(combat:find("void Combat::applyExtensions", 1, true))
local body = combat:sub(start)
local snapshot = assert(body:find("const auto primaryTarget = player->getAttackedCreature()", 1, true))
local loop = assert(body:find("for (const auto &targetCreature : targets)", 1, true))
assert(snapshot < loop, "snapshot target identity before processing AoE victims")
for _, text in ipairs({
	"return !damage.suppressCharms && (!isAutoAttack || target == primaryTarget)",
	"targetDamage.suppressCharms = damage.suppressCharms || (isAutoAttack && targetCreature != primaryTarget)",
	"if (canApplyOffensiveCharm(targetCreature) && !canApplyCritical",
	"if (canApplyOffensiveCharm(targetCreature) && raceId == savageBlowRaceid)",
	"damage = targetDamage",
	"targetCreature->setCombatDamage(targetDamage)",
}) do
	assert(body:find(text, 1, true), text)
end
local game = read("src/game/game.cpp")
assert(game:find("targetMonster->setLastHitSuppressCharms(damage.suppressCharms)", 1, true))
assert(game:find("!damage.suppressCharms && canApplyOffensiveCharm && targetMonster", 1, true))
-- Health change events clear damage.origin before the final pass, so leech charms must read the retained origin.
for _, name in ipairs({ "applyManaLeech", "applyLifeLeech" }) do
	local leechStart = assert(game:find("void Game::" .. name, 1, true), name)
	local leech = game:sub(leechStart, assert(game:find("\n}", leechStart, true)))
	assert(leech:find("damage.originalOrigin == ORIGIN_RANGED", 1, true), name .. " uses the retained origin")
	assert(not leech:find("damage.origin ==", 1, true), name .. " does not use the cleared origin")
end
local messageStart = assert(game:find("void Game::buildMessageAsAttacker", 1, true))
local message = game:sub(messageStart, assert(game:find("\n}", messageStart, true)))
assert(message:find("damage.originalOrigin == ORIGIN_RANGED", 1, true), "the charm message uses the retained origin")
assert(not message:find("damage.origin ==", 1, true), "the charm message does not use the cleared origin")
local impactStart = assert(game:find("uint16_t getMeleeWeaponImpactEffect", 1, true))
local impact = game:sub(impactStart, assert(game:find("\n\t}", impactStart, true)))
assert(impact:find("damage.originalOrigin != ORIGIN_MELEE", 1, true), "the weapon impact effect uses the retained origin")
assert(not impact:find("damage.origin !=", 1, true), "the weapon impact effect does not use the cleared origin")
local monster = read("src/creatures/monsters/monster.cpp")
assert(monster:find("!getLastHitSuppressCharms() && activeCharm == CHARM_CARNAGE", 1, true))
print("PASS: AoE target snapshot, per-target suppression, critical/leech and Carnage source contracts")
