-- Engine stand-ins for the Store tests. The Store modules, the catalog and the
-- XML registries are the real ones; only the engine classes are replaced.
local environment = {}

CORE_DIRECTORY = "data"
PLAYERSEX_FEMALE, PLAYERSEX_MALE = 0, 1
CLIENTOS_NEW_LINUX, CLIENTOS_NEW_WINDOWS, CLIENTOS_NEW_MAC = 4, 5, 6
CLIENTOS_OTCLIENT_LINUX, CLIENTOS_OTCLIENT_WINDOWS = 10, 11
MESSAGE_EVENT_ADVANCE = 19
ITEM_DECORATION_KIT = 23398
ITEM_HEALTH_CASK_START, ITEM_HEALTH_CASK_END = 25879, 25883
ITEM_MANA_CASK_START, ITEM_MANA_CASK_END = 25889, 25893
ITEM_SPIRIT_CASK_START, ITEM_SPIRIT_CASK_END = 25899, 25902
ITEM_ATTRIBUTE_DESCRIPTION, ITEM_ATTRIBUTE_STORE, ITEM_ATTRIBUTE_DATE = "description", "store", "date"

function table.contains(list, value)
	for _, entry in pairs(list) do
		if entry == value then
			return true
		end
	end
	return false
end

function systemTime()
	return 1
end

local function failOnLog(message, reason)
	error("unexpected Store log: " .. tostring(message) .. " " .. tostring(reason))
end
logger = { warn = failOnLog, error = failOnLog }

-- The catalog reads only optional features from the configuration.
configKeys = {}
configManager = {
	getBoolean = function()
		return false
	end,
	getNumber = function()
		return 1
	end,
}

-- Hireling offers are part of the catalog, but these tests do not buy them.
local anyValue = setmetatable({}, {
	__index = function()
		return { 1 }
	end,
})
HIRELING_SKILLS, HIRELING_OUTFITS = anyValue, anyValue

local function readFile(path)
	local file = assert(io.open(path, "rb"))
	local contents = file:read("*a")
	file:close()
	return contents
end

local function eachRegistration(path, tag, callback)
	for attributes in readFile(path):gmatch("<" .. tag .. "%s+([^>]+)>") do
		local entry = {}
		for key, value in attributes:gmatch('(%w+)="([^"]*)"') do
			entry[key] = value
		end
		callback(entry)
	end
end

environment.items, environment.mounts, environment.outfits = {}, {}, {}
eachRegistration("data/items/items.xml", "item", function(entry)
	local first = tonumber(entry.id or entry.fromid)
	if first then
		for id = first, tonumber(entry.toid) or first do
			environment.items[id] = entry.name
		end
	end
end)
eachRegistration("data/XML/mounts.xml", "mount", function(entry)
	environment.mounts[tonumber(entry.id)] = { name = entry.name, clientId = tonumber(entry.clientid) }
end)
eachRegistration("data/XML/outfits.xml", "outfit", function(entry)
	environment.outfits[tonumber(entry.looktype)] = { name = entry.name, sex = tonumber(entry.type) }
end)

function ItemType(id)
	return {
		getId = function()
			return environment.items[id] and id or 0
		end,
		getName = function()
			return environment.items[id] or ""
		end,
		isStackable = function()
			return false
		end,
		getWeight = function(_, count)
			return 100 * count
		end,
	}
end

function Mount(id)
	local mount = environment.mounts[id]
	return mount and {
		getClientId = function()
			return mount.clientId
		end,
	}
end

function BatchUpdate()
	return { add = function() end, delete = function() end }
end

function addPlayerEvent(callback, _, ...)
	callback(...)
end

-- Records typed writes, so a test can read a packet back field by field.
function NetworkMessage()
	local writes = {}
	local message = { writes = writes }
	for method, kind in pairs({ addByte = "u8", addU16 = "u16", addU32 = "u32", addString = "string" }) do
		message[method] = function(_, value)
			assert(type(value) == (kind == "string" and "string" or "number"), method .. " received a " .. type(value))
			writes[#writes + 1] = { kind = kind, value = value }
		end
	end
	function message:sendToPlayer(player)
		player.packets[#player.packets + 1] = writes
	end
	function message.delete() end
	return message
end

function environment.reader(writes)
	local position = 0
	return function(kind)
		position = position + 1
		local write = assert(writes[position], "the packet ended before the next " .. kind)
		assert(write.kind == kind, string.format("field %d is %s, expected %s", position, write.kind, kind))
		return write.value
	end, function()
		return position == #writes
	end
end

local players = {}
Player = setmetatable({}, {
	__call = function(_, id)
		return players[id]
	end,
})

package.path = "data/libs/?.lua;" .. package.path
GameStore = require("gamestore.constants")
dofile("data/modules/scripts/gamestore/gamestore.lua")
GameStore.insertHistory = function(_, _, description, amount)
	environment.history[#environment.history + 1] = { description = description, amount = amount }
end

function environment.eachOffer(callback)
	for _, category in ipairs(GameStore.Categories) do
		for _, offer in ipairs(category.offers or {}) do
			callback(offer, category)
		end
	end
end

-- options: sex, coins, version, os, access, slots, capacity, failKit, failMount, failPayment
function environment.newPlayer(options)
	options = options or {}
	environment.history = {}
	local kv = {}
	local player = setmetatable({
		packets = {},
		kits = {},
		mounts = {},
		outfits = {},
		summaries = {},
		coins = options.coins or 5000,
		debits = 0,
		created = 0,
	}, { __index = Player })

	local function store(prefix)
		return {
			get = function(_, key)
				return kv[prefix .. key]
			end,
			set = function(_, key, value)
				kv[prefix .. key] = value
			end,
			scoped = function(_, scope)
				return store(prefix .. scope .. ".")
			end,
		}
	end
	local inbox = {
		getItems = function()
			return player.kits
		end,
		getMaxCapacity = function()
			return options.slots or 100
		end,
		addItem = function(_, id, count)
			assert(id == ITEM_DECORATION_KIT and count == 1, "only decoration kits are delivered")
			player.created = player.created + 1
			if options.failKit == player.created then
				return nil
			end
			local kit = { attributes = {} }
			function kit:setAttribute(key, value)
				self.attributes[key] = value
			end
			function kit:setCustomAttribute(key, value)
				assert(key == "unWrapId")
				self.target = value
			end
			function kit:setOwner(owner)
				self.owner = owner
			end
			function kit:remove()
				for index, other in ipairs(player.kits) do
					if other == self then
						return table.remove(player.kits, index)
					end
				end
				error("a kit was removed twice")
			end
			table.insert(player.kits, kit)
			return kit
		end,
	}

	local methods = {
		getId = 1,
		getAccountId = 1,
		getSex = options.sex or PLAYERSEX_MALE,
		getClient = { version = options.version or 1532, os = options.os or CLIENTOS_NEW_WINDOWS },
		getOutfit = { lookHead = 1, lookBody = 2, lookLegs = 3, lookFeet = 4 },
		getStoreInbox = inbox,
		getFreeCapacity = options.capacity or 100000,
		getTibiaCoins = 0,
	}
	for name, value in pairs(methods) do
		player[name] = function()
			return value
		end
	end
	function player:getVocation()
		return {
			getId = function()
				return 1
			end,
		}
	end
	function player:kv()
		return store("")
	end
	function player:getTransferableCoins()
		return self.coins
	end
	function player:removeTransferableAndTibiaCoins(amount)
		if options.failPayment then
			return false
		end
		self.coins = self.coins - amount
		self.debits = self.debits + 1
		return true
	end
	function player:removeTibiaCoins(amount)
		return self:removeTransferableAndTibiaCoins(amount)
	end
	-- Access characters can wear everything, but own only what they bought.
	function player:hasOutfit(lookType, addons, ownedOnly)
		if options.access and not ownedOnly then
			return true
		end
		local owned = self.outfits[lookType]
		return owned ~= nil and bit.band(owned, addons) == addons
	end
	function player:addOutfitAddon(lookType, addons)
		assert(addons == 3)
		self.outfits[lookType] = 3
		return true
	end
	function player:removeOutfit(lookType)
		self.outfits[lookType] = nil
	end
	function player:removeOutfitAddon(lookType, addons)
		self.outfits[lookType] = bit.band(self.outfits[lookType], bit.bnot(addons))
	end
	function player:hasMount(id, ownedOnly)
		return options.access and not ownedOnly or self.mounts[id] == true
	end
	function player:addMount(id)
		if options.failMount then
			return false
		end
		self.mounts[id] = true
		return true
	end
	function player:removeMount(id)
		self.mounts[id] = nil
	end
	function player:createTransactionSummary(_, count, id)
		self.summaries[#self.summaries + 1] = { id = id, count = count }
	end
	function player:sendButtonIndication() end
	function player:sendTextMessage() end
	function player:showInfoModal(_, message)
		self.modal = message
	end
	players[1] = player
	return player
end

-- Sends the real purchase request through the packet handler.
function environment.buy(player, offerId)
	player:kv():set(GameStore.Kv.purchaseCooldown, 0)
	local debits = player.debits
	parseBuyStoreOffer(player:getId(), {
		getU32 = function()
			return offerId
		end,
		getByte = function()
			return 0
		end,
	})
	return player.debits - debits
end

return environment
