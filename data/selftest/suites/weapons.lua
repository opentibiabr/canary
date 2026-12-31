-- What the weapons of the scripts and of items.xml give to their items. To attack needs a player who is in the map, so the unit tests
-- cover the attack, its script and its costs.

-- The arrows whose weapon is a script of both data packs, with the level that they ask for.
local scriptedArrows = {
	{ id = 3448, name = "poison arrow", level = 0 },
	{ id = 3449, name = "burst arrow", level = 0 },
	{ id = 35901, name = "diamond arrow", level = 150 },
	{ id = 53168, name = "shatterstorm arrow", level = 50 },
	{ id = 53169, name = "firestorm arrow", level = 125 },
	{ id = 53170, name = "terrastorm arrow", level = 125 },
	{ id = 53171, name = "froststorm arrow", level = 125 },
	{ id = 53172, name = "thunderstorm arrow", level = 125 },
}

SelfTest.suite("weapons", { description = "the items that scripts and items.xml make weapons" }, function(suite)
	suite:test("an arrow with a script has its type and its level", function(t)
		for _, arrow in ipairs(scriptedArrows) do
			local itemType = ItemType(arrow.id)
			t:equal(itemType:getName():lower(), arrow.name)
			t:equal(itemType:getWeaponType(), WEAPON_AMMO, arrow.name)
			t:equal(itemType:getRequiredLevel(), arrow.level, arrow.name)
		end
	end)

	suite:test("a weapon of items xml has its type and its level", function(t)
		local powerBolt = ItemType(3450)
		t:equal(powerBolt:getWeaponType(), WEAPON_AMMO)
		t:equal(powerBolt:getRequiredLevel(), 55)
		t:equal(ItemType(3350):getWeaponType(), WEAPON_DISTANCE, "the bow")
	end)

	suite:test("a shield is not a weapon", function(t)
		t:equal(Weapon(WEAPON_SHIELD), nil)
		t:equal(Weapon(WEAPON_NONE), nil)
	end)

	suite:test("a weapon refuses what is not a function", function(t)
		t:expectLog("[Weapon::bindFunction] Failed to load event")
		t:main(function()
			-- Without register, so no item of the server receives it.
			local weapon = Weapon(WEAPON_AMMO)
			t:equal(weapon:onUseWeapon(5), false)
			t:equal(
				weapon:onUseWeapon(function()
					return true
				end),
				true
			)
		end)
	end)
end)
