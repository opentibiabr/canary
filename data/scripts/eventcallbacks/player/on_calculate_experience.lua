local soulCondition = Condition(CONDITION_SOUL, CONDITIONID_DEFAULT)
soulCondition:setTicks(4 * 60 * 1000)
soulCondition:setParameter(CONDITION_PARAM_SOULGAIN, 1)

local function useStamina(player, isStaminaEnabled)
	if not player then
		return false
	end

	local staminaMinutes = player:getStamina()
	if staminaMinutes == 0 then
		return
	end

	local playerId = player:getId()
	if not playerId or not _G.NextUseStaminaTime[playerId] then
		return false
	end

	local currentTime = os.time()
	local timePassed = currentTime - _G.NextUseStaminaTime[playerId]
	if timePassed <= 0 then
		return
	end

	if timePassed > 60 then
		if staminaMinutes > 2 then
			staminaMinutes = staminaMinutes - 2
		else
			staminaMinutes = 0
		end
		_G.NextUseStaminaTime[playerId] = currentTime + 120
		player:removePreyStamina(120)
	else
		staminaMinutes = staminaMinutes - 1
		_G.NextUseStaminaTime[playerId] = currentTime + 60
		player:removePreyStamina(60)
	end
	if isStaminaEnabled then
		player:setStamina(staminaMinutes)
	end
end

local function useStaminaXpBoost(player)
	if not player then
		return false
	end

	local xpBoostMinutes = player:getXpBoostTime() / 60
	if xpBoostMinutes == 0 then
		return
	end

	local playerId = player:getId()
	if not playerId then
		return false
	end

	local currentTime = os.time()
	local timePassed = currentTime - _G.NextUseXpStamina[playerId]
	if timePassed <= 0 then
		return
	end

	local xpBoostLeftMinutesByDailyReward = player:kv():get("daily-reward-xp-boost") or 0
	if timePassed > 60 then
		if xpBoostMinutes > 2 then
			xpBoostMinutes = xpBoostMinutes - 2
			if xpBoostLeftMinutesByDailyReward > 2 then
				player:kv():set("daily-reward-xp-boost", xpBoostLeftMinutesByDailyReward - 2)
			end
		else
			xpBoostMinutes = 0
			player:kv():remove("daily-reward-xp-boost")
		end
		_G.NextUseXpStamina[playerId] = currentTime + 120
	else
		xpBoostMinutes = xpBoostMinutes - 1
		if xpBoostLeftMinutesByDailyReward > 0 then
			player:kv():set("daily-reward-xp-boost", xpBoostLeftMinutesByDailyReward - 1)
		end
		_G.NextUseXpStamina[playerId] = currentTime + 60
	end
	player:setXpBoostTime(xpBoostMinutes * 60)
end

local function useConcoctionTime(player)
	if not player then
		return false
	end

	local playerId = player:getId()
	if not playerId or not _G.NextUseConcoctionTime[playerId] then
		return false
	end

	local currentTime = os.time()
	local timePassed = currentTime - _G.NextUseConcoctionTime[playerId]
	if timePassed <= 0 then
		return false
	end

	local deduction = 60
	if timePassed > 60 then
		_G.NextUseConcoctionTime[playerId] = currentTime + 120
		deduction = 120
	else
		_G.NextUseConcoctionTime[playerId] = currentTime + 60
	end
	Concoction.experienceTick(player, deduction)
end

local callback = EventCallback("PlayerOnCalculateExperienceBaseEvent")

function callback.playerOnCalculateExperience(player, target, exp, rawExp)
	if not target or target:isPlayer() then
		return exp
	end

	-- Soul regeneration
	local vocation = player:getVocation()
	if player:getSoul() < vocation:getMaxSoul() and exp >= player:getLevel() then
		soulCondition:setParameter(CONDITION_PARAM_SOULTICKS, vocation:getSoulGainTicks())
		player:addCondition(soulCondition)
	end

	-- Apply XP Boost (Store or Daily Reward)
	useStaminaXpBoost(player)

	local xpBoostTimeLeft = player:getXpBoostTime()
	local hasXpBoost = xpBoostTimeLeft > 0
	local xpBoostPercent = hasXpBoost and player:getXpBoostPercent() or 0

	-- Stamina Bonus
	local staminaBonusXp = 1
	if configManager.getBoolean(configKeys.STAMINA_SYSTEM) then
		useStamina(player, true)
		staminaBonusXp = player:getFinalBonusStamina()
		player:setStaminaXpBoost(staminaBonusXp * 100)
	end

	-- Concoction System
	useConcoctionTime(player)

	-- Apply Boosted Creature Bonus
	if target:getName():lower() == Game.getBoostedCreature():lower() then
		exp = exp * 2
	end

	-- Prey System
	if configManager.getBoolean(configKeys.PREY_ENABLED) then
		local monsterType = target:getType()
		if monsterType and monsterType:raceId() > 0 then
			exp = math.ceil((exp * player:getPreyExperiencePercentage(monsterType:raceId())) / 100)
		end
	end

	-- VIP Bonus Experience
	if configManager.getBoolean(configKeys.VIP_SYSTEM_ENABLED) then
		local vipBonusExp = configManager.getNumber(configKeys.VIP_BONUS_EXP)
		if vipBonusExp > 0 and player:isVip() then
			exp = exp * (1 + math.min(vipBonusExp, 100) / 100)
		end
	end

	-- Soul War Experience by Taint
	if SoulWarQuest then
		local monsterType = target:getType()
		if monsterType and monsterType:getName() and table.contains(SoulWarQuest.bagYouDesireMonsters, monsterType:getName()) then
			local taintLevel = player:getTaintLevel() or 0
			if taintLevel > 0 then
				local taintBoost = SoulWarQuest.taintExperienceBoostMap[taintLevel] and SoulWarQuest.taintExperienceBoostMap[taintLevel].boost or 0
				exp = exp * (1 + taintBoost / 100)
			end
		end
	end

	-- Final Adjustments: Low Level Bonus and Base Rate
	local lowLevelBonusExp = player:getFinalLowLevelBonus()
	local baseRateExp = player:getFinalBaseRateExperience()

	-- Return final experience value
	return (exp * (1 + xpBoostPercent / 100 + lowLevelBonusExp / 100)) * staminaBonusXp * baseRateExp
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
