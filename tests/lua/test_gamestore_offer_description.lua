-- Contract test for the modern Game Store GetOfferDescription request.
-- Run: luajit tests/lua/test_gamestore_offer_description.lua

local function assertEqual(actual, expected, message)
	if actual ~= expected then
		error(string.format("%s: expected %s, got %s", message, tostring(expected), tostring(actual)), 2)
	end
end

local function readFile(path)
	local file, err = io.open(path, "rb")
	assert(file, err)
	local contents = file:read("*a")
	file:close()
	return contents
end

local sentDescriptions = {}
package.preload["gamestore.helpers"] = function()
	return { useOfferConfigure = function() end }
end
package.preload["gamestore.senders"] = function()
	local function noop() end
	return {
		openStore = noop,
		sendShowStoreOffers = noop,
		sendShowStoreOffersOnOldProtocol = noop,
		sendStoreError = noop,
		sendStorePurchaseSuccessful = noop,
		sendUpdatedStoreBalances = noop,
		sendStoreTransactionHistory = noop,
		sendHomePage = noop,
		sendOfferDescription = function(player, offerId, description)
			sentDescriptions[#sentDescriptions + 1] = {
				player = player,
				offerId = offerId,
				description = description,
			}
		end,
	}
end

package.preload["gamestore.bundles"] = function()
	return {}
end

local offers = {
	[4242] = { description = "Captured offer description" },
}
local player = {
	getId = function()
		return 7
	end,
	getClient = function()
		return { version = 1530 }
	end,
}

GameStore = {
	RecivedPackets = { C_GetOfferDescription = 0xE8 },
	getOfferById = function(offerId)
		return offers[offerId]
	end,
}
Player = function(playerId)
	if playerId == 7 then
		return player
	end
	return nil
end

local parsers = dofile("data/libs/gamestore/parsers.lua")

local function messageWithOfferId(offerId)
	local reads = 0
	return {
		getU32 = function()
			reads = reads + 1
			return offerId
		end,
		getReadCount = function()
			return reads
		end,
	}
end

local knownOfferMessage = messageWithOfferId(4242)
assertEqual(parsers.onRecvbyte(player, knownOfferMessage, 0xE8), true, "the Game Store module owns opcode E8")
assertEqual(knownOfferMessage.getReadCount(), 1, "GetOfferDescription consumes one U32 offer id")
assertEqual(#sentDescriptions, 1, "known offer receives one description response")
assertEqual(sentDescriptions[1].player, player, "response targets the requesting player")
assertEqual(sentDescriptions[1].offerId, 4242, "response preserves the requested offer id")
assertEqual(sentDescriptions[1].description, "Captured offer description", "response uses the normalized catalog description")

local unknownOfferMessage = messageWithOfferId(9999)
assertEqual(parsers.onRecvbyte(player, unknownOfferMessage, 0xE8), true, "unknown offer request is still fully consumed")
assertEqual(unknownOfferMessage.getReadCount(), 1, "unknown offer request consumes its payload")
assertEqual(#sentDescriptions, 1, "unknown offer does not emit a response")

local legacyPlayer = {
	getId = function()
		return 8
	end,
	getClient = function()
		return { version = 1100 }
	end,
}
Player = function(playerId)
	if playerId == 7 then
		return player
	elseif playerId == 8 then
		return legacyPlayer
	end
	return nil
end

local legacyMessage = messageWithOfferId(4242)
assertEqual(parsers.onRecvbyte(legacyPlayer, legacyMessage, 0xE8), true, "legacy opcode E8 is consumed without Store semantics")
assertEqual(legacyMessage.getReadCount(), 1, "legacy opcode payload remains fully consumed")
assertEqual(#sentDescriptions, 1, "pre-12.91 clients never receive modern offer descriptions")

local protocolSource = readFile("src/server/network/protocol/protocolgame.cpp")
local modulesSource = readFile("data/modules/modules.xml")
local sendersSource = readFile("data/libs/gamestore/senders.lua")
assert(not protocolSource:find("recvbyte == CLIENT_PACKET_OFFER_DESCRIPTION", 1, true), "current profiles must not bypass the registered Game Store recvbyte module")
assert(protocolSource:find("g_modules().executeOnRecvbyte(player, msg, recvbyte)", 1, true), "protocol dispatcher must retain module ownership for registered packets")
assert(modulesSource:find('<module type="recvbyte" byte="232" delay="100" script="gamestore/gamestore.lua"/>', 1, true), "offer-description requests need an opcode-scoped anti-spam delay")

local senderStart = assert(sendersSource:find("local function sendOfferDescription", 1, true))
local senderEnd = assert(sendersSource:find("local function sendShowStoreOffers", senderStart, true))
local senderBody = sendersSource:sub(senderStart, senderEnd - 1)
local responseOpcode = assert(senderBody:find("msg:addByte(0xEA)", 1, true))
local responseOfferId = assert(senderBody:find("msg:addU32(offerId)", 1, true))
local responseDescription = assert(senderBody:find('msg:addString(description, "sendOfferDescription - description")', 1, true))
assert(responseOpcode < responseOfferId and responseOfferId < responseDescription, "OfferDescription must encode 0xEA, U32 offer id, then string")

print("Game Store offer description contract: ok")
