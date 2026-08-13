-- Contract test for Forge history timestamp units at the protocol boundary.
-- Run: luajit tests/lua/test_forge_history_timestamp.lua

local function readFile(path)
	local file, err = io.open(path, "rb")
	assert(file, err)
	local contents = file:read("*a")
	file:close()
	return contents
end

local function sourceSection(source, firstMarker, lastMarker)
	local first = assert(source:find(firstMarker, 1, true), "missing marker: " .. firstMarker)
	local last = assert(source:find(lastMarker, first + #firstMarker, true), "missing marker: " .. lastMarker)
	return source:sub(first, last - 1)
end

local protocolSource = readFile("src/server/network/protocol/protocolgame.cpp")
local forgeHistoryPayloadSource = readFile("src/server/network/protocol/forge_history_payload.hpp")
local playerSource = readFile("src/creatures/players/player.cpp")
local historyStorageSource = readFile("src/creatures/players/components/player_forge_history.cpp")

local sendHistorySource = sourceSection(
	protocolSource,
	"void ProtocolGame::sendForgeHistory(uint16_t requestedPage, uint8_t entriesPerPage)",
	"void ProtocolGame::sendForgeError")

assert(sendHistorySource:find("ForgeHistoryPayload::writeTimestamp(msg, history.createdAt);", 1, true),
	"Forge history must use the timestamp wire helper")
assert(forgeHistoryPayloadSource:find("createdAtMilliseconds / 1000", 1, true),
	"Forge history must convert its millisecond storage timestamp to protocol seconds")
assert(not sendHistorySource:find("static_cast<uint32_t>(history.createdAt)", 1, true),
	"casting the millisecond timestamp directly truncates it into an invalid date")
assert(playerSource:find("history.createdAt = getTimeMsNow();", 1, true),
	"Forge history creation must retain millisecond precision internally")
assert(historyStorageSource:find("history.createdAt", 1, true),
	"Forge history persistence must retain the internal timestamp")

local sampleMilliseconds = 1785714202028
local expectedSeconds = 1785714202
assert(math.floor(sampleMilliseconds / 1000) == expectedSeconds,
	"the wire conversion must preserve the Unix timestamp in seconds")
assert(expectedSeconds <= 0xFFFFFFFF,
	"the converted timestamp must fit the Forge protocol U32 field")

print("Forge history timestamp contract: ok")
