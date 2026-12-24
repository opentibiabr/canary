-- Standalone source contract for the current-client store summary packet.
-- Run from the repository root with: lua tests/lua/test_taskboard_store_summary_wire.lua

local protocolFile = assert(io.open("src/server/network/protocol/protocolgame.cpp", "r"))
local protocol = protocolFile:read("*a")
protocolFile:close()

local summary = assert(protocol:match("void ProtocolGame::sendCyclopediaCharacterStoreSummary%(%)%s*{(.-)std::vector<uint16_t> m_hSkills"))
assert(summary:find('get("weekly-expansion-unlocked")', 1, true))
assert(summary:find("CyclopediaStoreSummaryProtocol::writeAccessState(msg", 1, true))
assert(summary:find("getTaskHuntingSlotById", 1, true) == nil)

local payloadFile = assert(io.open("src/server/network/protocol/cyclopedia_store_summary_payload.hpp", "r"))
local payload = payloadFile:read("*a")
payloadFile:close()

local writer = assert(payload:match("inline void writeAccessState%b()%s*(%b{})"))
local previous = 0
for _, field in ipairs({ "preySlots", "preyWildcards", "permanentWeeklyTaskExpansion", "collectionTokens", "charmExpansion", "hirelings" }) do
	local position = assert(writer:find("state." .. field, 1, true), field)
	assert(position > previous, field)
	previous = position
end

print("\n1 passed, 0 failed")
