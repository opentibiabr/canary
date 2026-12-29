-- "Expose Weakness" and "Sap Strength" became auras that unlock by level, and "Mentor Other"
-- was removed, so no spell is registered under these names any more. A spell teacher that
-- still offered one of them could only answer "You cannot learn this spell." and make the
-- server log a missing spell. This test keeps the old names out of the teachers that used
-- to offer them: keyword nodes, spell list sentences and level answers alike.
-- Run from the repository root with: lua tests/lua/test_npc_spell_offers.lua

local removedSpells = { "expose weakness", "sap strength", "mentor other" }

local spellTeachers = {
	"barnabas_dee",
	"enpa_rudra",
	"gundralph",
	"malunga",
	"myra",
	"romir",
	"shalmar",
	"tamoril",
	"tothdral",
}

for _, name in ipairs(spellTeachers) do
	local path = "data-otservbr-global/npc/" .. name .. ".lua"
	local file = assert(io.open(path, "r"))
	local source = file:read("*a"):lower()
	file:close()
	for _, spell in ipairs(removedSpells) do
		assert(not source:find(spell, 1, true), path .. " still offers the removed spell '" .. spell .. "'")
	end
end

print(string.format("%d passed, 0 failed", #spellTeachers))
