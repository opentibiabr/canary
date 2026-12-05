local function columnExists(tableName, columnName)
	local result = db.storeQuery(string.format("SHOW COLUMNS FROM `%s` LIKE '%s';", tableName, columnName))
	if not result then
		return false
	end
	Result.free(result)
	return true
end

local function backfillSkillXp(levelCol, xpCol)
	return db.query(string.format(
		[[
		UPDATE `player_wizard_skills`
		SET `%s` = CASE
			WHEN `%s` <= 1 THEN 0
			WHEN `%s` <= 20 THEN (`%s` - 1) * 100
			WHEN `%s` <= 50 THEN 1900 + (`%s` - 20) * 250
			WHEN `%s` <= 80 THEN 9400 + (`%s` - 50) * 600
			WHEN `%s` <= 95 THEN 27400 + (`%s` - 80) * 1500
			ELSE 49900 + (`%s` - 95) * 3000
		END
		WHERE `%s` > 1 AND `%s` = 0;
	]],
		xpCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		levelCol,
		xpCol
	))
end

function onUpdateDatabase()
	logger.info("Updating database to version 63 (Wizard global skill XP and archetype affinities)")

	if not columnExists("player_wizard_skills", "magical_power_xp") and not db.query([[
		ALTER TABLE `player_wizard_skills`
		ADD COLUMN `magical_power_xp` bigint(20) UNSIGNED NOT NULL DEFAULT '0' AFTER `magical_power`;
	]]) then
		return false
	end

	if not columnExists("player_wizard_skills", "magical_control_xp") and not db.query([[
		ALTER TABLE `player_wizard_skills`
		ADD COLUMN `magical_control_xp` bigint(20) UNSIGNED NOT NULL DEFAULT '0' AFTER `magical_control`;
	]]) then
		return false
	end

	if not columnExists("player_wizard_skills", "magical_knowledge_xp") and not db.query([[
		ALTER TABLE `player_wizard_skills`
		ADD COLUMN `magical_knowledge_xp` bigint(20) UNSIGNED NOT NULL DEFAULT '0' AFTER `magical_knowledge`;
	]]) then
		return false
	end

	if not columnExists("player_wizard_skills", "skill_combat_xp") and not db.query([[
		ALTER TABLE `player_wizard_skills`
		ADD COLUMN `skill_combat_xp` bigint(20) UNSIGNED NOT NULL DEFAULT '0' AFTER `skill_combat`;
	]]) then
		return false
	end

	if not columnExists("player_wizard_skills", "wizard_affinity") and not db.query([[
		ALTER TABLE `player_wizard_skills`
		ADD COLUMN `wizard_affinity` varchar(32) NOT NULL DEFAULT 'NONE' AFTER `skill_combat_xp`;
	]]) then
		return false
	end

	if not backfillSkillXp("magical_power", "magical_power_xp") then
		return false
	end
	if not backfillSkillXp("magical_control", "magical_control_xp") then
		return false
	end
	if not backfillSkillXp("magical_knowledge", "magical_knowledge_xp") then
		return false
	end
	if not backfillSkillXp("skill_combat", "skill_combat_xp") then
		return false
	end

	return true
end
