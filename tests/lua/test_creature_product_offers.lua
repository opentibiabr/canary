-- Run from the repository root: luajit tests/lua/test_creature_product_offers.lua
local function noop() end
local shops = {}
Game = {}
function Game.createNpcType(name)
	return {
		register = function(_, config)
			shops[name] = config.shop
		end,
	}
end
KeywordHandler = { new = noop }
FocusModule = { new = noop }
NpcHandler = {
	new = function()
		return { setCallback = noop, setMessage = noop, addModule = noop }
	end,
}
VOCATION = { BASE_ID = { SORCERER = 1, DRUID = 2 } }
function GetFormattedShopCategoryNames()
	return ""
end

dofile("data-otservbr-global/npc/khanna.lua")
dofile("data-otservbr-global/npc/gladys.lua")

-- Each ID should be listed once, at the price of the named product.
local function check(npc, name, id, price)
	local found = false
	for _, offer in ipairs(shops[npc]) do
		if offer.itemName == name or offer.clientId == id then
			assert(offer.itemName == name and offer.clientId == id, npc .. ": wrong product for " .. offer.itemName)
			assert(not found, npc .. ": duplicate offer for " .. name)
			assert(offer.sell == price, npc .. ": wrong price for " .. name)
			found = true
		end
	end
	assert(found, npc .. ": missing offer for " .. name)
end

check("Khanna", "bashmu fang", 36820, 600)
check("Khanna", "bashmu feather", 36823, 350)
check("Khanna", "bashmu tongue", 36821, 400)
check("Gladys", "werebear fur", 22057, 185)
check("Gladys", "werebear skull", 22056, 195)
