-- What the weapons of the scripts and of items.xml give to their items. To attack needs a player who is in the map, so the unit tests
-- cover the attack, its script and its costs.

-- The arrows whose weapon is a script of data, which both data packs load.
local scriptedArrows = {
	{ id = 3448, name = "poison arrow" },
	{ id = 3449, name = "burst arrow" },
	{ id = 35901, name = "diamond arrow" },
	{ id = 53168, name = "shatterstorm arrow" },
	{ id = 53169, name = "firestorm arrow" },
	{ id = 53170, name = "terrastorm arrow" },
	{ id = 53171, name = "froststorm arrow" },
	{ id = 53172, name = "thunderstorm arrow" },
}

SelfTest.suite("weapons", { description = "the items that scripts and items.xml make weapons" }, function(suite)
	suite:test("an arrow with a script has its type and its level", function(t)
		for _, arrow in ipairs(scriptedArrows) do
			local itemType = ItemType(arrow.id)
			t:equal(itemType:getName():lower(), arrow.name)
			t:equal(itemType:getWeaponType(), WEAPON_AMMO, arrow.name)
			t:equal(itemType:getRequiredLevel(), SelfTest.levelOfWeaponScript(arrow.name), arrow.name)
		end
	end)

	suite:test("a weapon of items xml has its type and its level", function(t)
		local powerBolt = ItemType(3450)
		t:equal(powerBolt:getWeaponType(), WEAPON_AMMO)
		local items = assert(SelfTest.readXml(CORE_DIRECTORY .. "/items/items.xml"), "cannot read items.xml")
		local level = items:match('<item id="3450".-</item>'):match('key="level" value="(%d+)"')
		t:equal(powerBolt:getRequiredLevel(), tonumber(level))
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
