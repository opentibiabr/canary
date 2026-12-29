-- Consistency tests for the house catalog of the Store.
-- Run from the repository root: luajit tests/lua/test_store_house_catalog.lua
package.path = "tests/lua/helpers/?.lua;" .. package.path
local environment = require("store_environment")

local itemsFile = assert(io.open("data/items/items.xml", "rb"))
local itemsXml = itemsFile:read("*a")
itemsFile:close()

-- Item IDs may be registered only once.
local registered = {}
for id in itemsXml:gmatch('<item%s+id="(%d+)"') do
	assert(not registered[id], "item " .. id .. " is registered twice")
	registered[id] = true
end

local function definition(id)
	local start = itemsXml:find('<item id="' .. id .. '"', 1, true)
	return start and itemsXml:sub(start, itemsXml:find("</item>", start, true))
end

local ids = {}
environment.eachOffer(function(offer, category)
	if type(offer.id) == "number" and offer.id >= 70010 then
		assert(not ids[offer.id], "duplicate offer id " .. offer.id)
		ids[offer.id] = true
	end
	assert(offer.type ~= nil, tostring(offer.name) .. " has no type")
	if offer.type == GameStore.OfferTypes.OFFER_TYPE_HOUSE or offer.type == GameStore.OfferTypes.OFFER_TYPE_ITEM_BED then
		assert(offer.count and offer.count >= 1 and offer.price > 0, offer.name .. " has no count or price")
		assert(offer.icons and #offer.icons > 0, offer.name .. " has no icon in " .. category.name)
	end
	if offer.type == GameStore.OfferTypes.OFFER_TYPE_ITEM_BED then
		assert(#offer.itemtype == 2, offer.name .. " needs two parts")
		for _, id in ipairs(offer.itemtype) do
			local bed = assert(definition(id), offer.name .. " has an unknown part")
			assert(bed:find('value="bed"', 1, true), offer.name .. " part " .. id .. " is not a bed")
			assert(bed:find('key="partnerdirection"', 1, true), offer.name .. " part " .. id .. " has no partner")
		end
	end
end)

-- Every state that an item can switch to exists.
for _, path in ipairs({ "store_bundle_decorations", "store_house_lights" }) do
	local handler
	local used = {}
	function Action()
		handler = {
			id = function(_, id)
				assert(not used[id], path .. " registers " .. id .. " twice")
				used[id] = true
			end,
			register = function() end,
		}
		return handler
	end
	dofile("data/scripts/actions/items/" .. path .. ".lua")
	for id in pairs(used) do
		local visited, current = {}, id
		repeat
			visited[current] = true
			assert(environment.items[current], path .. " uses the unknown item " .. current)
			local item = {
				getId = function()
					return current
				end,
				transform = function(_, nextId)
					current = nextId
				end,
			}
			assert(handler.onUse(nil, item), path .. " cannot use " .. current)
		until visited[current]
		assert(current == id, path .. " does not return to " .. id)
	end
end

print("Store house catalog tests passed")
