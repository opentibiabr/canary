function Combat:getPositions(creature, variant)
	local positions = {}
	function onTargetTile(creature, position)
		positions[#positions + 1] = position
	end

	self:setCallback(CALLBACK_PARAM_TARGETTILE, "onTargetTile")
	self:execute(creature, variant)
	return positions
end

function Combat:getTargets(creature, variant)
	local targets = {}
	function onTargetCreature(creature, target)
		targets[#targets + 1] = target
	end

	self:setCallback(CALLBACK_PARAM_TARGETCREATURE, "onTargetCreature")
	self:execute(creature, variant)
	return targets
end

-- Damage of a weapon skill spell with a published base power. The average follows the base power, the weapon skill and
-- the attack value; the flat level part comes on top. CipSoft does not publish the spread, 10% matches the other spells.
function getSkillBasePowerDamage(player, skill, attack, basePower)
	local damage = basePower * (skill / 100) * (attack / 10) + player:calculateFlatDamageHealing()
	return -damage * 0.9, -damage * 1.1
end

-- Knight healing scales with magic level and shielding since the Vocation Adjustments of June 2026, and the base
-- powers are published (15 Bruise Bane, 70 Wound Cleansing, 225 Fair Wound Cleansing, 500 Intense Wound Cleansing).
-- CipSoft does not publish the formula itself. The two values below are an estimate, not an official number: one
-- magic level counts as much as ten points of shielding, and the factor is calibrated against heals reported by
-- players on the official worlds. Replace them when official figures are available.
local KNIGHT_HEALING_FACTOR = 0.23
local SHIELDING_PER_MAGIC_LEVEL = 10

function getKnightHealing(player, magicLevel, basePower)
	local scaling = magicLevel + player:getEffectiveSkillLevel(SKILL_SHIELD) / SHIELDING_PER_MAGIC_LEVEL
	local healing = basePower * KNIGHT_HEALING_FACTOR * scaling + player:calculateFlatDamageHealing()
	return healing * 0.9, healing * 1.1
end
