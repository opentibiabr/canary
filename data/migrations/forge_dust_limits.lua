-- Convert the Exaltation Forge dust limits from the old steps of 1 to steps of 20.
-- Raises an error instead of returning false: the server records the version unless the migration raises one.
function onUpdateDatabase()
	logger.info("Updating database to version 61 (expand Exaltation Forge dust limits)")

	-- The server goes on to the next file when a migration fails. Recording 61 after a failed 60 would hide 60 from
	-- the next start, so wait for it.
	local result = db.storeQuery("SELECT `value` FROM `server_config` WHERE `config` = 'db_version'")
	if not result then
		error("Could not read the database version")
	end
	local version = Result.getNumber(result, "value")
	Result.free(result)
	if version ~= 60 then
		error("Migration 61 needs migration 60 to finish first")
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
