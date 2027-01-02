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

	-- The entry of an item and its weapon script can each name a type, and the server keeps the one of the script. When they name two
	-- skills, the item fights with another skill than its entry says.
	suite:test("a melee weapon of items xml fights with the skill of its entry", function(t)
		local skillTypes = { sword = WEAPON_SWORD, club = WEAPON_CLUB, axe = WEAPON_AXE, fist = WEAPON_FIST }
		local items = assert(SelfTest.readXml(CORE_DIRECTORY .. "/items/items.xml"), "cannot read items.xml")
		local id, name, checked = nil, nil, 0
		local wrong = {}
		for line in items:gmatch("[^\r\n]+") do
			local itemId = line:match('^\t<item id="(%d+)"') or line:match('^\t<item fromid="(%d+)"')
			if itemId then
				id, name = tonumber(itemId), line:match('name="([^"]*)"')
			elseif id then
				-- Two tabs: the type of the entry, and not the one of its script.
				local key, value = line:match('^\t\t<attribute key="(%a+)" value="(%a+)"')
				local entryType = key and key:lower() == "weapontype" and skillTypes[value:lower()]
				if entryType then
					checked = checked + 1
					if ItemType(id):getWeaponType() ~= entryType then
						wrong[#wrong + 1] = string.format("%s (%d)", name, id)
					end
				end
			end
		end
		t:truthy(checked > 300, "the melee weapons of items.xml were read")
		t:equal(table.concat(wrong, ", "), "", "weapons whose script has another type")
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
