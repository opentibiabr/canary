-- Delivery and rollback tests for the house offers of the Store.
-- Run from the repository root: luajit tests/lua/test_store_house_purchase.lua
package.path = "tests/lua/helpers/?.lua;" .. package.path
local environment = require("store_environment")

local function isCask(id)
	return id >= ITEM_HEALTH_CASK_START and id <= ITEM_SPIRIT_CASK_END
end

local checked, sets, beds = 0, 0, 0
environment.eachOffer(function(offer)
	local isBed = offer.type == GameStore.OfferTypes.OFFER_TYPE_ITEM_BED
	if offer.type ~= GameStore.OfferTypes.OFFER_TYPE_HOUSE and not isBed then
		return
	end

	local parts = type(offer.itemtype) == "table" and offer.itemtype or { offer.itemtype }
	local expected = {}
	for _, id in ipairs(parts) do
		assert((environment.items[id] or "") ~= "", offer.name .. " delivers the unknown item " .. tostring(id))
		for _ = 1, isCask(id) and 1 or offer.count do
			expected[#expected + 1] = id
		end
	end

	-- Everything is delivered to the buyer and charged once.
	local player = environment.newPlayer({ slots = #expected })
	assert(environment.buy(player, offer.id) == 1, offer.name .. " was not charged exactly once")
	assert(#player.kits == #expected, offer.name .. " delivered the wrong number of kits")
	for index, kit in ipairs(player.kits) do
		assert(kit.target == expected[index] and kit.owner == player, offer.name)
		assert(kit.attributes.store or offer.movable, offer.name)
	end
	if not isBed then
		assert(#player.summaries == #parts, offer.name .. " has an incomplete summary")
		for index, summary in ipairs(player.summaries) do
			assert(summary.id == parts[index], offer.name)
		end
	end

	-- The inbox must have room for every kit.
	player = environment.newPlayer({ slots = #expected - 1 })
	assert(environment.buy(player, offer.id) == 0 and #player.kits == 0, offer.name .. " ignored a full inbox")

	-- No kit, charge or summary remains when the delivery or the payment fails.
	for _, options in ipairs({ { failKit = #expected }, { failPayment = true } }) do
		player = environment.newPlayer(options)
		assert(environment.buy(player, offer.id) == 0, offer.name)
		assert(#player.kits == 0 and #player.summaries == 0 and #environment.history == 0, offer.name .. " was not rolled back")
	end

	checked = checked + 1
	sets = sets + ((not isBed and #parts > 1) and 1 or 0)
	beds = beds + (isBed and 1 or 0)
end)

assert(sets == 33 and beds == 25, string.format("unexpected catalog: %d sets, %d beds", sets, beds))
print(string.format("Store house purchase tests passed (%d offers)", checked))
