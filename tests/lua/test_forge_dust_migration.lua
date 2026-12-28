-- Runs migration 62 of both data packs with a stubbed database.
-- Run from the repository root: lua tests/lua/test_forge_dust_migration.lua
local function run(path, version, updateSucceeds)
	local queries, freed = {}, 0
	logger = { info = function() end, error = function() end }
	db = {
		storeQuery = function(query)
			assert(query:find("db_version", 1, true))
			return version and 1 or false
		end,
		query = function(query)
			queries[#queries + 1] = query
			return updateSucceeds
		end,
	}
	Result = {
		getNumber = function()
			return version
		end,
		free = function()
			freed = freed + 1
		end,
	}
	onUpdateDatabase = nil
	dofile(path)
	local ok = pcall(onUpdateDatabase)
	assert(freed == (version and 1 or 0), "the version result is freed")
	return ok, queries
end

for _, path in ipairs({ "data-canary/migrations/62.lua", "data-otservbr-global/migrations/62.lua" }) do
	local ok, queries = run(path, 61, true)
	assert(ok and #queries == 1, path .. ": converts once after migration 61")
	assert(queries[1]:find("100 + ((`forge_dust_level` - 100) * 20)", 1, true), path .. ": steps of 20 above 100")
	assert(queries[1]:find("WHERE `forge_dust_level` > 100", 1, true), path .. ": keeps the base limit")

	-- The server records the version unless the migration raises an error.
	ok, queries = run(path, 60, true)
	assert(not ok and #queries == 0, path .. ": waits for migration 61")
	ok, queries = run(path, nil, true)
	assert(not ok and #queries == 0, path .. ": stops without a version")
	assert(not run(path, 61, false), path .. ": a failed update is not recorded")
end

print("PASS: Forge dust migration order, conversion and failure handling")
