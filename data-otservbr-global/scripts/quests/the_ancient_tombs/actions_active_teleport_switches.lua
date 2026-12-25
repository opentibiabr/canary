local config = {
	[12121] = Storage.Quest.U7_4.TheAncientTombs.ThalasSwitchesGlobalStorage,
	[12122] = Storage.Quest.U7_4.TheAncientTombs.DiprathSwitchesGlobalStorage,
	[12123] = Storage.Quest.U7_4.TheAncientTombs.AshmunrahSwitchesGlobalStorage,
}

local function resetScript(position, storage, playerId)
	local item = Tile(position):getItemById(2773)
	if item then
		item:transform(2772)
	end

	local player = Player(playerId)
	if player then
		player:setStorageValue(storage, player:getStorageValue(storage) - 1)
	end
end

local theAncientActiveTeleport = Action()
function theAncientActiveTeleport.onUse(player, item, fromPosition, target, toPosition, isHotkey)
	local storage = config[item.actionid]
	if not storage then
		return true
	end

	if item.itemid ~= 2772 then
		return false
	end

	player:setStorageValue(storage, player:getStorageValue(storage) + 1)
	item:transform(2773)
	addEvent(resetScript, 20 * 60 * 1000, toPosition, storage, player:getId())
	return true
end

for actionId in pairs(config) do
	theAncientActiveTeleport:aid(actionId)
end

theAncientActiveTeleport:register()
