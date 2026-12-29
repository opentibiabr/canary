-- Purchase and package-content tests for the Store bundles.
-- Run from the repository root: luajit tests/lua/test_store_bundles.lua
package.path = "tests/lua/helpers/?.lua;" .. package.path
local environment = require("store_environment")

local bundles = {}
environment.eachOffer(function(offer)
	if offer.type == GameStore.OfferTypes.OFFER_TYPE_BUNDLE then
		bundles[#bundles + 1] = offer
	end
end)
assert(#bundles == 6, "expected the six Store bundles")

local function countKeys(list)
	local count = 0
	for _ in pairs(list) do
		count = count + 1
	end
	return count
end

local function assertNothingDelivered(player, message)
	assert(player.debits == 0 and player.coins == 5000, message .. ": coins were charged")
	assert(#player.kits == 0, message .. ": a decoration kit was kept")
	assert(#environment.history == 0, message .. ": the purchase was recorded")
end

-- Every component exists in the server registries under the advertised name.
for _, bundle in ipairs(bundles) do
	local outfit = bundle.products[1]
	for sex, lookType in pairs({ [PLAYERSEX_MALE] = bundle.sexId.male, [PLAYERSEX_FEMALE] = bundle.sexId.female }) do
		local registered = assert(environment.outfits[lookType], bundle.name .. " has an unknown outfit")
		assert(registered.sex == sex and outfit.name == "Full " .. registered.name .. " Outfit", bundle.name .. " outfit mismatch")
	end
	local mount = assert(environment.mounts[bundle.mountId], bundle.name .. " has an unknown mount")
	assert(bundle.products[2].name == mount.name and bundle.products[2].id == mount.clientId, bundle.name .. " mount mismatch")
	for _, id in ipairs(bundle.decorations) do
		assert((environment.items[id] or "") ~= "", bundle.name .. " has an unknown decoration")
	end
end

-- A purchase delivers everything once and charges once, for both sexes.
for _, bundle in ipairs(bundles) do
	for _, sex in ipairs({ PLAYERSEX_FEMALE, PLAYERSEX_MALE }) do
		local player = environment.newPlayer({ sex = sex })
		assert(environment.buy(player, bundle.id) == 1, bundle.name .. " was not charged exactly once")
		assert(player.coins == 5000 - bundle.price and #environment.history == 1)
		assert(player.outfits[bundle.sexId.male] == 3 and player.outfits[bundle.sexId.female] == 3)
		assert(player.mounts[bundle.mountId])
		assert(#player.kits == #bundle.decorations)
		for index, kit in ipairs(player.kits) do
			assert(kit.target == bundle.decorations[index] and kit.owner == player and kit.attributes.store)
		end

		assert(environment.buy(player, bundle.id) == 0, bundle.name .. " was sold twice")
		assert(#player.kits == #bundle.decorations and #environment.history == 1)
	end
end

local bundle = bundles[1]
local male, female = bundle.sexId.male, bundle.sexId.female

-- Owning the outfit and the mount blocks the purchase. Owning only one does not.
local owner = environment.newPlayer()
owner.outfits[male], owner.mounts[bundle.mountId] = 3, true
assert(environment.buy(owner, bundle.id) == 0)
assertNothingDelivered(owner, "an owned bundle")

local mountOwner = environment.newPlayer()
mountOwner.mounts[bundle.mountId] = true
assert(environment.buy(mountOwner, bundle.id) == 1 and mountOwner.outfits[male] == 3)

-- Access lets a character wear everything, but it is not ownership.
local gamemaster = environment.newPlayer({ access = true })
assert(environment.buy(gamemaster, bundle.id) == 1, "access was counted as ownership")
assert(gamemaster.outfits[male] == 3 and gamemaster.mounts[bundle.mountId])

-- Requests that cannot be honoured change nothing.
for message, options in pairs({
	["not enough coins"] = { coins = bundle.price - 1 },
	["full Store inbox"] = { slots = 0 },
	["no capacity"] = { capacity = 0 },
	["old client"] = { version = 1100 },
}) do
	local player = environment.newPlayer(options)
	assert(environment.buy(player, bundle.id) == 0, message)
	assert(player.debits == 0 and #player.kits == 0 and countKeys(player.outfits) == 0 and countKeys(player.mounts) == 0, message)
end

-- A failure in the middle removes the kits and restores the exact previous cosmetics.
for _, testBundle in ipairs(bundles) do
	for message, options in pairs({
		["kit failure"] = { failKit = #testBundle.decorations },
		["mount failure"] = { failMount = true },
		["payment failure"] = { failPayment = true },
	}) do
		local player = environment.newPlayer(options)
		player.outfits[testBundle.sexId.male] = 1
		assert(environment.buy(player, testBundle.id) == 0, message)
		assertNothingDelivered(player, message)
		assert(player.outfits[testBundle.sexId.male] == 1, message .. ": the previous addon was not restored")
		assert(player.outfits[testBundle.sexId.female] == nil and countKeys(player.mounts) == 0, message)
	end
end
local paymentFailure = environment.newPlayer({ failPayment = true })
paymentFailure.mounts[bundle.mountId] = true
environment.buy(paymentFailure, bundle.id)
assert(paymentFailure.mounts[bundle.mountId], "a mount owned before the purchase was removed")
assert(countKeys(paymentFailure.outfits) == 0)

-- Reads the StoreOffers packet the way the 15.32 client does.
local function readOffers(player, category)
	player.packets = {}
	sendShowStoreOffers(player:getId(), category)
	local packet
	for _, writes in ipairs(player.packets) do
		if writes[1].value == GameStore.SendingPackets.S_StoreOffers then
			packet = writes
		end
	end
	local read, finished = environment.reader(packet)
	local offers = {}
	local function appearance()
		local kind = read("u8")
		if kind == GameStore.ConverType.SHOW_NONE then
			return { kind = kind, image = read("string") }
		end
		local look = { kind = kind, id = read("u16") }
		if kind == GameStore.ConverType.SHOW_OUTFIT then
			look.colours = { read("u8"), read("u8"), read("u8"), read("u8") }
		end
		return look
	end

	read("u8")
	read("string")
	read("u32")
	read("u8")
	assert(read("u8") == 0)
	read("u16")
	local reasons = {}
	for index = 1, read("u16") do
		reasons[index] = read("string")
	end
	for _ = 1, read("u16") do
		local offer = { products = {} }
		offer.name = read("string")
		for _ = 1, read("u8") do
			offer.id = read("u32")
			read("u16")
			read("u32")
			read("u8")
			if read("u8") == 1 then
				assert(read("u8") == 1)
				local index = read("u16")
				offer.reason = assert(reasons[index + 1], "the packet has no disable reason " .. index)
			end
			assert(read("u8") ~= GameStore.States.STATE_SALE)
		end
		offer.look = appearance()
		read("u8")
		read("u16")
		read("u16")
		read("u32")
		read("u8")
		for index = 1, read("u16") do
			local name = read("string")
			offer.products[index] = appearance()
			offer.products[index].name = name
		end
		offers[offer.id] = offer
	end
	assert(finished(), "the packet has unread fields")
	return offers
end

local category = GameStore.getCategoryByOffer(bundle.id)
for _, client in ipairs({
	{ version = 1532, os = CLIENTOS_NEW_WINDOWS, native = true },
	{ version = 1525, os = CLIENTOS_NEW_LINUX, native = true },
	{ version = 1532, os = CLIENTOS_NEW_MAC, native = true },
	{ version = 1532, os = CLIENTOS_OTCLIENT_WINDOWS, native = false },
}) do
	for _, sex in ipairs({ PLAYERSEX_FEMALE, PLAYERSEX_MALE }) do
		local offers = readOffers(environment.newPlayer({ sex = sex, version = client.version, os = client.os }), category)
		for _, expected in ipairs(bundles) do
			local offer = assert(offers[expected.id])
			assert(offer.look.image == expected.icons[1] and not offer.reason)
			if client.native then
				assert(#offer.products == #expected.products, "the client did not receive the package contents")
				local outfit = offer.products[1]
				assert(outfit.id == (sex == PLAYERSEX_FEMALE and expected.sexId.female or expected.sexId.male))
				assert(table.concat(outfit.colours, ",") == "1,2,3,4")
				for index = 2, #expected.products do
					assert(offer.products[index].name == expected.products[index].name)
					assert(offer.products[index].id == expected.products[index].id)
				end
			else
				assert(#offer.products == 0, "OTClient cannot read outfit products")
			end
		end
	end
end

-- Offers disabled for the same reason all point to that reason.
local fullInbox = environment.newPlayer({ slots = 0 })
for _, offer in pairs(readOffers(fullInbox, category)) do
	assert(offer.reason and offer.reason:find("Not enough free slots", 1, true), offer.name .. " shows the wrong reason")
end

print("Store bundle tests passed")
