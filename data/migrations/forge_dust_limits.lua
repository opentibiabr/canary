-- Convert the Exaltation Forge dust limits from the old steps of 1 to steps of 20.
-- Raises an error instead of returning false: the server records the version unless the migration raises one.
function onUpdateDatabase()
	logger.info("Updating database to version 62 (expand Exaltation Forge dust limits)")

	-- Older servers go on to the next file when a migration fails. Recording 62 after a failed 61 would hide 61 from
	-- the next start, so wait for it.
	local result = db.storeQuery("SELECT `value` FROM `server_config` WHERE `config` = 'db_version'")
	if not result then
		error("Could not read the database version")
	end
	local version = Result.getNumber(result, "value")
	Result.free(result)
	if version ~= 61 then
		error("Migration 62 needs migration 61 to finish first")
	end

	if not db.query([[
		UPDATE `players`
		SET `forge_dust_level` = 100 + ((`forge_dust_level` - 100) * 20)
		WHERE `forge_dust_level` > 100;
	]]) then
		error("Failed to expand existing Exaltation Forge dust limits")
	end

	return true
end
