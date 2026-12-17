-- Exercise the registered weapon callbacks. Each one must retain its own combat object.
local registered, hit = {}, nil
local elements = { "PHYSICAL", "FIRE", "EARTH", "ICE", "ENERGY" }
local missiles = { "SHATTER", "FIRE", "TERRA", "FROST", "THUNDER" }
for index, name in ipairs(elements) do
	_G["COMBAT_" .. name .. "DAMAGE"] = name
	_G["CONST_ANI_" .. missiles[index] .. "STORMARROW"] = 63 + index
end
COMBAT_PARAM_TYPE, COMBAT_PARAM_DISTANCEEFFECT = 1, 2

function createCombatArea(matrix)
	local size = 0
	for _, row in ipairs(matrix) do
		for _, cell in ipairs(row) do
			if cell ~= 0 then
				size = size + 1
			end
		end
	end
	assert(matrix[3][3] == 3 and size == 13)
	return matrix
end

function Combat()
	local combat = {}
	function combat:setParameter(key, value)
		if key then
			self[key] = value
		end
	end
	function combat:setOrigin() end
	function combat:setCallback(_, name)
		self.damage = assert(_G[name])
	end
	function combat:setArea(area)
		self.area = area
	end
	function combat:execute()
		hit = self
		return true
	end
	return combat
end

function Weapon()
	local weapon = {}
	function weapon:id(id)
		self.item = id
	end
	function weapon:level(level)
		self.minimum = level
	end
	function weapon:action(action)
		self.use = action
	end
	function weapon:register()
		assert(not registered[self.item])
		registered[self.item] = self
	end
	return weapon
end

dofile("data/scripts/weapons/scripts/storm_arrows.lua")
local player = {
	getLevel = function()
		return 125
	end,
	getEffectiveSkillLevel = function()
		return 100
	end,
}
for index, damage in ipairs(elements) do
	local arrow = assert(registered[53167 + index])
	assert(arrow.minimum == (index == 1 and 50 or 125))
	assert(arrow.use == "removecount")
	assert(arrow.onUseWeapon(player, {}) and hit.area)
	assert(hit[COMBAT_PARAM_TYPE] == damage and hit[COMBAT_PARAM_DISTANCEEFFECT] == 63 + index)
	local low, high = hit.damage(player, 0, index == 1 and 27 or 21, 1)
	assert(low == -25 and high == (index == 1 and -268 or -214))
end
