-- Several worlds with the same accounts (docs/systems/multiworld.md).
Worlds = {}

-- True in a world that uses the accounts of another database.
function Worlds.isAdditional()
	return configManager.getString(configKeys.ACCOUNTS_DATABASE) ~= ""
end

local function readColumn(query, column)
	local values = {}
	local resultId = db.storeQuery(query)
	if resultId then
		repeat
			table.insert(values, Result.getString(resultId, column))
		until not Result.next(resultId)
		Result.free(resultId)
	end
	return values
end

-- Databases of the other worlds. Empty with only one world, and nil when they cannot be read.
local function otherDatabases()
	local own = configManager.getString(configKeys.MYSQL_DB)
	local main = Worlds.isAdditional() and configManager.getString(configKeys.ACCOUNTS_DATABASE) or own
	local databases = readColumn("SELECT " .. db.escapeString(main) .. " AS `value` UNION ALL SELECT `value` FROM `" .. main .. "`.`server_config` WHERE `config` LIKE 'world\\_schema:%'", "value")
	-- The main world is always in the answer.
	if #databases == 0 then
		return nil
	end

	local others = {}
	for _, database in ipairs(databases) do
		if database ~= own then
			table.insert(others, database)
		end
	end
	return others
end

-- The own world is not checked here: Game.getNormalizedPlayerName does it.
function Worlds.isPlayerNameUsedInOthers(name)
	local databases = otherDatabases()
	if not databases then
		logger.error("[Worlds] Cannot read the list of worlds, so the name '{}' was refused", name)
		return true
	end
	for _, database in ipairs(databases) do
		local total = readColumn("SELECT COUNT(*) AS `total` FROM `" .. database .. "`.`players` WHERE `name` = " .. db.escapeString(name), "total")[1]
		if total ~= "0" then
			if not total then
				logger.error("[Worlds] Cannot read the characters of the world '{}', so the name '{}' was refused", database, name)
			end
			return true
		end
	end
	return false
end
