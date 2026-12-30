local storeItemID = {
	-- registered item ids here are not tradable with players
	-- these items can be set to movable at items.xml
	-- 500 charges exercise weapons
	28552, -- exercise sword
	28553, -- exercise axe
	28554, -- exercise club
	28555, -- exercise bow
	28556, -- exercise rod
	28557, -- exercise wand
	44065, -- exercise shield

	-- 50 charges exercise weapons
	28540, -- training sword
	28541, -- training axe
	28542, -- training club
	28543, -- training bow
	28544, -- training wand
	28545, -- training club
	44064, -- training shield

	-- magic gold and magic converter (activated/deactivated)
	28525, -- magic gold converter
	28526, -- magic gold converter
	23722, -- gold converter
	25719, -- gold converter

	-- foods
	29408, -- roasted wyvern wings
	29409, -- carrot pie
	29410, -- tropical marinated tiger
	29411, -- delicatessen salad
	29412, -- chilli con carniphila
	29413, -- svargrond salmon filet
	29414, -- carrion casserole
	29415, -- consecrated beef
	29416, -- overcooked noodles
}

local callback = EventCallback("PlayerOnTradeRequestBaseEvent")

function callback.playerOnTradeRequest(player, target, item)
	if item:getActionId() == IMMOVABLE_ACTION_ID then
		return false
	end

	if table.contains(storeItemID, item.itemid) then
		return false
	end
	return true
end

-- Runs before the other callbacks of this event.
callback:priority(100)
callback:register()
