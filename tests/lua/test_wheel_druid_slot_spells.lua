-- Source contract of the Druid augment slots, as shown by the official Wheel of Destiny planner:
-- Strong Ice Wave on the inner north-east and the outer south-west nodes, Heal Friend on the two middle nodes.

local file = assert(io.open("src/io/io_wheel.cpp", "r"))
local source = file:read("*a"):gsub("\r\n", "\n")
file:close()

local expected = {
	SLOT_RED_50 = "Strong Ice Wave",
	SLOT_BLUE_200 = "Strong Ice Wave",
	SLOT_RED_MIDDLE_100 = "Heal Friend",
	SLOT_BLUE_MIDDLE_100 = "Heal Friend",
}

for slot, spell in pairs(expected) do
	local found = false
	for name in source:gmatch("WheelSlots_t::" .. slot .. ', points, "([^"]+)"') do
		found = found or name == spell
		local other = spell == "Strong Ice Wave" and "Heal Friend" or "Strong Ice Wave"
		assert(name ~= other, slot .. " must not raise " .. other)
	end
	assert(found, slot .. " must raise " .. spell)
end

print("test_wheel_druid_slot_spells: ok")
