function onUpdateDatabase()
	local column = db.storeQuery("SHOW COLUMNS FROM `player_kills` LIKE 'weight'")
	if column then
		Result.free(column)
		return true
	end
	if not db.query("ALTER TABLE `player_kills` ADD COLUMN `weight` DOUBLE NOT NULL DEFAULT 1") then
		error("Cannot store Expert PvP frag weights")
	end
	return true
end
