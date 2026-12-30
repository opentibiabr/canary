local callback = EventCallback("PlayerOnGainSkillTriesBaseEvent")

function callback.playerOnGainSkillTries(player, skill, tries)
	-- Dawnport skills limit
	if IsRunningGlobalDatapack() and isSkillGrowthLimited(player, skill) then
		return 0
	end

	if not APPLY_SKILL_MULTIPLIER then
		return tries
	end

	-- Default skill rate settings
	local rateSkillStages = configManager.getBoolean(configKeys.RATE_USE_STAGES) and skillsStages or nil
	local currentSkillLevel = player:getSkillLevel(skill)
	local baseRate = configManager.getNumber(configKeys.RATE_SKILL)

	-- Special case for magic level
	if skill == SKILL_MAGLEVEL then
		rateSkillStages = configManager.getBoolean(configKeys.RATE_USE_STAGES) and magicLevelStages or nil
		currentSkillLevel = player:getBaseMagicLevel()
		baseRate = configManager.getNumber(configKeys.RATE_MAGIC)
	end

	-- Calculate skill rate from stages and schedule
	local skillRate = getRateFromTable(rateSkillStages, currentSkillLevel, baseRate)
	skillRate = (SCHEDULE_SKILL_RATE ~= 100) and (skillRate * SCHEDULE_SKILL_RATE / 100) or skillRate

	-- Apply VIP boost if applicable
	if configManager.getBoolean(configKeys.VIP_SYSTEM_ENABLED) and player:isVip() then
		local vipBonusSkill = math.min(configManager.getNumber(configKeys.VIP_BONUS_SKILL), 100)
		skillRate = skillRate + (skillRate * (vipBonusSkill / 100))
	end

	-- Calculate and return the final experience gain
	return tries * skillRate
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
