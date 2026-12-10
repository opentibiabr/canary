-- Teleports whose StepIn script owns admission and destination.
-- The startup loader clears each teleport's native destination and binds the
-- action id to the teleport item only, in every world configuration mode, so the
-- engine never moves a player before the script decides. See
-- docs/maps/scripted-teleports.md.
ScriptedTeleports = {
	-- The Dream Courts
	[23103] = {
		{ x = 33619, y = 32526, z = 15 },
		{ x = 32211, y = 32081, z = 15 },
		{ x = 32720, y = 32270, z = 8 },
		{ x = 33618, y = 32546, z = 13 },
		{ x = 32208, y = 32033, z = 13 },
	},
}
