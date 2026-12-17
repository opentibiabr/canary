local area = createCombatArea({
	{ 0, 0, 1, 0, 0 },
	{ 0, 1, 1, 1, 0 },
	{ 1, 1, 3, 1, 1 },
	{ 0, 1, 1, 1, 0 },
	{ 0, 0, 1, 0, 0 },
})

local function registerArrow(id, level, damageType, missile, effect)
	local combat = Combat()
	combat:setParameter(COMBAT_PARAM_TYPE, damageType)
	combat:setParameter(COMBAT_PARAM_EFFECT, effect)
	combat:setParameter(COMBAT_PARAM_DISTANCEEFFECT, missile)
	combat:setParameter(COMBAT_PARAM_CASTSOUND, SOUND_EFFECT_TYPE_DIST_ATK_BOW)
	combat:setParameter(COMBAT_PARAM_BLOCKARMOR, damageType == COMBAT_PHYSICALDAMAGE)
	combat:setOrigin(ORIGIN_RANGED)
	combat:setArea(area)

	-- Use the same distance scaling as diamond arrows for the full elemental hit.
	function onGetStormArrowDamage(player, _, attack, factor)
		local skill = player:getEffectiveSkillLevel(SKILL_DISTANCE)
		local base = player:getLevel() / 5
		return -base, -(base + 0.09 * factor * skill * attack)
	end

	combat:setCallback(CALLBACK_PARAM_SKILLVALUE, "onGetStormArrowDamage")
	local arrow = Weapon(WEAPON_AMMO)
	function arrow.onUseWeapon(player, variant)
		return combat:execute(player, variant)
	end

	arrow:id(id)
	arrow:level(level)
	arrow:action("removecount")
	arrow:register()
end

registerArrow(53168, 50, COMBAT_PHYSICALDAMAGE, CONST_ANI_SHATTERSTORMARROW, CONST_ME_EXPLOSIONAREA)
registerArrow(53169, 125, COMBAT_FIREDAMAGE, CONST_ANI_FIRESTORMARROW, CONST_ME_FIREAREA)
registerArrow(53170, 125, COMBAT_EARTHDAMAGE, CONST_ANI_TERRASTORMARROW, CONST_ME_POISONAREA)
registerArrow(53171, 125, COMBAT_ICEDAMAGE, CONST_ANI_FROSTSTORMARROW, CONST_ME_ICEAREA)
registerArrow(53172, 125, COMBAT_ENERGYDAMAGE, CONST_ANI_THUNDERSTORMARROW, CONST_ME_ENERGYAREA)
