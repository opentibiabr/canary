-- Source-level lifetime contract, not native combat execution.
-- Run from the repository root: lua tests/lua/test_shield_debuff_lifetime_contract.lua
local function read(path)
	local file = assert(io.open(path, "r"))
	local text = file:read("*a")
	file:close()
	return text
end

local condition = read("src/creatures/conditions/attributes.cpp")
local renewal = assert(condition:match("void ConditionAttributes::addCondition(.-)bool ConditionAttributes::unserializeProp"))
assert(renewal:find("shieldAttackDamageReductionBonus = conditionAttrs%->shieldAttackDamageReductionBonus;%s*%+%+shieldAttackRevision;"))
local setter = assert(condition:match("void ConditionAttributes::setShieldAttackDamageReductionBonus(.-)uint64_t ConditionAttributes::getShieldAttackRevision"))
assert(setter:find("std::clamp(value, 0, 50)", 1, true))
assert(setter:find("++shieldAttackRevision", 1, true))
assert(read("src/creatures/conditions/attributes.hpp"):find("uint64_t shieldAttackRevision = 0", 1, true))

local game = read("src/game/game.cpp")
local consume = assert(game:match("%[weakAttacker = std::weak_ptr<Creature>%(attacker%), weakDebuff(.-)Game::consumeShieldAttackDebuff"))
assert(consume:find("revision = conditionAttributes ? conditionAttributes->getShieldAttackRevision() : 0", 1, true))
assert(consume:find("const auto debuff = weakDebuff.lock()", 1, true))
assert(consume:find("!debuffedAttacker->isRemoved() && debuff && debuff->getShieldAttackRevision() == revision", 1, true))
assert(consume:find("debuffedAttacker->removeCondition(debuff)", 1, true))
-- A target with health change events (every player has one) reaches the debuff with damage.origin already cleared, so
-- the auto-attack test and the melee reduction of the monk must read the source origin. The function takes that origin
-- from its first call and hands it to the call it makes after the events.
assert(game:find("if %(sourceOrigin == ORIGIN_NONE%) {%s+sourceOrigin = damage%.origin;"), "the first call must keep the origin of the hit")
local _, forwarded = game:gsub("damage%.origin = ORIGIN_NONE;%s+return combatChangeHealth%(attacker, target, damage, false, sourceOrigin%);", "")
assert(forwarded == 2, "both calls made after the health change events must hand the source origin on")
local debuffGuard = assert(game:match("applyVocationStanceDamageModifiers%(damage, attacker, target%);(.-)%[weakAttacker = std::weak_ptr<Creature>%(attacker%)"), "the stance modifiers must still run before the shield debuff")
assert(debuffGuard:find("applyWayOfTheMonkMeleeReduction(damage, attacker, targetPlayer, sourceOrigin);", 1, true), "the melee reduction of the monk must be called with the source origin")
assert(debuffGuard:find("const bool isAutoAttack = sourceOrigin == ORIGIN_MELEE || sourceOrigin == ORIGIN_RANGED || sourceOrigin == ORIGIN_FIST;", 1, true), "the shield debuff must tell an auto-attack by the source origin")
assert(not debuffGuard:gsub("//[^\n]*", ""):find("damage.origin", 1, true), "neither rule may depend on the cleared damage origin")
local monkReduction = assert(game:match("void applyWayOfTheMonkMeleeReduction%(CombatDamage &damage, const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Player> &targetPlayer, CombatOrigin sourceOrigin%)(.-)applyReduction%(damage%.primary%.value%)"), "the melee reduction of the monk must take the attacker and the source origin")
assert(monkReduction:find("sourceOrigin != ORIGIN_MELEE && sourceOrigin != ORIGIN_FIST", 1, true), "the melee reduction must read the source origin")
-- Wand and rod hits carry the melee origin too and must stay out of the melee reduction.
assert(monkReduction:find("attackerWeapon && attackerWeapon->getWeaponType() == WEAPON_WAND", 1, true), "the melee reduction must leave wand and rod hits alone")
-- The damage dealt buff is applied a second time here only while the origin is still set; that guard must not follow
-- the debuff to the source origin, or the buff would count twice against players.
assert(game:find("if %(damage%.origin != ORIGIN_NONE && attacker && damage%.primary%.type != COMBAT_HEALING%) {%s+damage%.primary%.value %*= attacker%->getBuff%(BUFF_DAMAGEDEALT%) / 100%.;"), "the damage dealt buff keeps its own origin guard")
local creature = read("src/creatures/creature.cpp")
local remove = assert(creature:match("void Creature::removeCondition%(const std::shared_ptr<Condition> &condition%)(.-)std::shared_ptr<Condition> Creature::getCondition"))
assert(remove:find("std::ranges::find(conditions, condition)", 1, true), "remove only the captured condition, never its replacement")
print("PASS: shield debuff revision on renewal/mutation, weak ownership, removal and identity source contracts")
