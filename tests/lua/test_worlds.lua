-- Run from the repository root: lua tests/lua/test_worlds.lua
-- The database is controlled at the binding boundary.

configKeys = { ACCOUNTS_DATABASE = 1, MYSQL_DB = 2 }
local config = {}
configManager = {
	getString = function(key)
		return config[key]
	end,
}
local errors = 0
logger = {
	error = function()
		errors = errors + 1
	end,
}

local registered, characters, queries
db = {
	escapeString = function(text)
		return "'" .. text:gsub("'", "\\'") .. "'"
	end,
	storeQuery = function(query)
		table.insert(queries, query)
		if query:find("server_config", 1, true) then
			local main = query:match("^SELECT '(.-)' AS"):gsub("\\'", "'")
			local values = { main }
			for _, database in ipairs(registered or {}) do
				table.insert(values, database)
			end
			return registered and { values = values, position = 1 } or false
		end
		local database, name = query:match("FROM `([^`]+)`%.`players` WHERE `name` = '([^']+)'")
		local names = characters[database]
		return names and { values = { names[name] and "1" or "0" }, position = 1 } or false
	end,
}
Result = {
	getString = function(result)
		return result.values[result.position]
	end,
	next = function(result)
		result.position = result.position + 1
		return result.values[result.position] ~= nil
	end,
	free = function() end,
}

dofile("data/libs/systems/worlds.lua")

local function world(own, main, others)
	config = { [configKeys.MYSQL_DB] = own, [configKeys.ACCOUNTS_DATABASE] = main }
	registered, queries, errors = others, {}, 0
end
characters = { main = { Alice = true }, second = { Bob = true }, third = {} }

-- One world: only the list of worlds is read.
world("main", "", {})
assert(not Worlds.isAdditional())
assert(not Worlds.isPlayerNameUsedInOthers("Alice"))
assert(#queries == 1)

-- The name of the database can have a quote.
world("canary's", "", {})
assert(not Worlds.isPlayerNameUsedInOthers("Alice"))
assert(#queries == 1 and errors == 0)
assert(queries[1]:find("SELECT 'canary\\'s' AS", 1, true))

-- The main world looks in the others, not in itself.
world("main", "", { "second", "third" })
assert(Worlds.isPlayerNameUsedInOthers("Bob"))
assert(not Worlds.isPlayerNameUsedInOthers("Alice"))
assert(queries[1]:find("`main`.`server_config`", 1, true))

-- An additional world looks in the main one too, and not in itself.
world("second", "main", { "second", "third" })
assert(Worlds.isAdditional())
assert(Worlds.isPlayerNameUsedInOthers("Alice"))
assert(not Worlds.isPlayerNameUsedInOthers("Bob"))

-- A world that cannot be read refuses the name.
world("main", "", { "missing" })
assert(Worlds.isPlayerNameUsedInOthers("Carol"))
assert(errors == 1)

-- The list of worlds cannot be read.
world("main", "", nil)
assert(Worlds.isPlayerNameUsedInOthers("Carol"))
assert(errors == 1)

print("test_worlds: ok")
