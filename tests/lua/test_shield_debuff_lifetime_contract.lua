-- Source-level lifetime contract, not native combat execution.
-- Run from the repository root: lua tests/lua/test_shield_debuff_lifetime_contract.lua
local function read(path)
	local file = assert(io.open(path, "r"))
	local text = file:read("*a")
	file:close()
	return text
end

local condition = read("src/creatures/conditions/condition.cpp")
local setter = assert(condition:match("bool Condition::setShieldAttackReduction(.-)\n}"))
assert(setter:find("++m_revision", 1, true), "a new reduction must change the revision")
local renewal = assert(condition:match("bool Condition::refresh(.-)\n}"))
assert(renewal:find("++m_revision", 1, true), "a renewed condition must change the revision")

local game = read("src/game/game.cpp")
local consume = assert(game:match("%[weakAttacker = std::weak_ptr<Creature>%(attacker%), weakDebuff(.-)Game::consumeShieldAttackDebuff"))
assert(consume:find("revision = shieldAttackDebuff->getRevision()", 1, true))
assert(consume:find("const auto debuff = weakDebuff.lock()", 1, true))
assert(consume:find("!debuffedAttacker->isRemoved() && debuff && debuff->getRevision() == revision", 1, true))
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
-- The damage dealt and damage received buffs belong to combatBlockHit, which runs once for each hit. A second place would
-- count them twice.
local _, dealt = game:gsub("getBuff%(BUFF_DAMAGEDEALT%)", "")
local _, received = game:gsub("getBuff%(BUFF_DAMAGERECEIVED%)", "")
assert(dealt == 1 and received == 1, "only one function may apply the damage buffs")
local blockHit = assert(game:match("\nbool Game::combatBlockHit(.-)\n}"))
local _, applied = blockHit:gsub("applyDamageBuffs%(damage%.", "")
local _, appliedAnywhere = game:gsub("applyDamageBuffs%(damage%.", "")
assert(applied == 4 and appliedAnywhere == 4, "combatBlockHit must apply the buffs once to each part, also for agony, and nothing else may")
local creature = read("src/creatures/creature.cpp")
local remove = assert(creature:match("void Creature::removeCondition%(const std::shared_ptr<Condition> &condition%)(.-)std::shared_ptr<Condition> Creature::getCondition"))
assert(remove:find("conditions.remove(getCreature(), condition)", 1, true), "remove only the captured condition, never its replacement")
local set = read("src/creatures/conditions/condition_set.cpp")
assert(set:find("[wanted = condition.get()](const Condition &other) { return &other == wanted; }", 1, true), "the set must compare the identity of the condition")
print("PASS: shield debuff revision on renewal/mutation, weak ownership, removal and identity source contracts")
