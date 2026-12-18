-- Soulpit soul cores must be requested from the item catalogue on every use (data-otservbr-global/lib/others/soulpit.lua)
-- Run: luajit tests/lua/test_soulpit_soul_cores.lua

local passed, failed, errors = 0, 0, {}

local function test(name, fn)
	local ok, err = pcall(fn)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		table.insert(errors, { name = name, err = err })
	end
end

local function assert_equal(actual, expected, msg)
	if actual ~= expected then
		error(string.format("%s (expected %s, got %s)", msg or "values differ", tostring(expected), tostring(actual)), 2)
	end
end

-- Stub the globals the library needs while it loads
Position = function(x, y, z)
	return { x = x, y = y, z = z }
end
local zone = {
	addArea = function() end,
	setRemoveDestination = function() end,
}
Zone = function()
	return zone
end

-- The catalogue is replaced by an items reload, as the engine does
local catalogue = { { id = 1 } }
local queries = 0
Game = {
	getSoulCoreItems = function()
		queries = queries + 1
		return catalogue
	end,
}

dofile("data-otservbr-global/lib/others/soulpit.lua")

CONST_ME_MAGIC_BLUE = 1
MESSAGE_EVENT_ADVANCE = 2

local function soulCoreItem(id, name)
	return {
		removed = false,
		getId = function()
			return id
		end,
		getName = function()
			return name
		end,
		getCount = function()
			return 2
		end,
		remove = function(self)
			self.removed = true
		end,
	}
end

local function catalogueItemType(id, name)
	return {
		getId = function()
			return id
		end,
		getName = function()
			return name
		end,
	}
end

test("does not keep item types in the definition", function()
	assert_equal(rawget(SoulPit, "soulCores"), nil, "item types must not be stored on SoulPit")
end)

test("asks the item catalogue on every call", function()
	local before = queries
	assert_equal(SoulPit.getSoulCores(), catalogue, "must return the catalogue list")

	catalogue = { { id = 2 }, { id = 3 } }
	assert_equal(SoulPit.getSoulCores(), catalogue, "must follow a rebuilt catalogue")
	assert_equal(queries, before + 2, "every call must query the catalogue")
end)

test("fusing soul cores rewards an item type of the current catalogue", function()
	catalogue = { catalogueItemType(777, "rebuilt soul core") }

	local reward
	local message
	local player = {
		addItem = function(_, id, count)
			reward = { id = id, count = count }
		end,
		getPosition = function()
			return { sendMagicEffect = function() end }
		end,
		sendTextMessage = function(_, _, text)
			message = text
		end,
	}
	local item = soulCoreItem(1, "rat soul core")
	local target = soulCoreItem(2, "bat soul core")

	assert_equal(SoulPit.onFuseSoulCores(player, item, target), true, "two soul cores must fuse")
	assert_equal(reward.id, 777, "the reward must come from the current catalogue")
	assert_equal(reward.count, 1, "one soul core must be rewarded")
	assert_equal(message:find("rebuilt soul core", 1, true) ~= nil, true, "the message must name the reward")
	assert_equal(item.removed and target.removed, true, "both fused soul cores must be consumed")
end)

print(string.format("\n%d passed, %d failed", passed, failed))
if #errors > 0 then
	print("\nFailed tests:")
	for _, e in ipairs(errors) do
		print(string.format("  FAIL: %s\n        %s", e.name, e.err))
	end
	os.exit(1)
end
