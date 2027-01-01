-- The spells and the runes of the scripts: how the server finds them, and what their registration refuses. To cast needs a player who says
-- the words, so the unit tests cover the checks, the target, the script and the costs.

-- Scripts of data, which both data packs load.
local instants = {
	{ file = "healing/light_healing", name = "Light Healing", words = "exura" },
	{ file = "healing/heal_friend", name = "Heal Friend", words = "exura sio" },
	{ file = "healing/intense_wound_cleansing", name = "Intense Wound Cleansing", words = "exura gran ico" },
}
local runes = {
	{ file = "sudden_death", name = "sudden death rune", item = 3155, id = 21 },
	{ file = "fire_bomb", name = "firebomb rune", item = 3192, id = 17 },
	{ file = "antidote_rune", name = "antidote rune", item = 3153, id = 31 },
	{ file = "soul_fire", name = "soulfire rune", item = 3195, id = 50 },
}

-- The number that a script gives to a method, so a change of balance does not break the test.
local function numberInScript(path, method)
	local text = assert(SelfTest.readXml(CORE_DIRECTORY .. "/scripts/" .. path .. ".lua"), "cannot read " .. path)
	return tonumber(text:match(":" .. method .. "%((%d+)%)") or 0)
end

SelfTest.suite("spells", { description = "the spells and the runes of the scripts and what a registration refuses" }, function(suite)
	suite:test("a spell is found by its name and by its words", function(t)
		for _, expected in ipairs(instants) do
			local spell = Spell(expected.words)
			t:truthy(spell, expected.words)
			t:equal(spell:name(), expected.name)
			t:equal((spell:words()), expected.words)
			t:truthy(spell == Spell(expected.name:upper()), expected.name .. " by its name")
			for _, method in ipairs({ "id", "level", "mana" }) do
				t:equal(spell[method](spell), numberInScript("spells/" .. expected.file, method), expected.name .. " " .. method)
			end
		end
	end)

	suite:test("the longest words win, and a text that is not for them is no spell", function(t)
		t:equal(Spell("EXURA SIO"):name(), "Heal Friend")
		t:equal(Spell('exura sio "Somebody"'):name(), "Heal Friend")
		for _, text in ipairs({ "exur", "exurax", "exura x", "exura siox", "exura gran ico x" }) do
			t:equal(Spell(text), nil, text)
		end
	end)

	suite:test("a rune is found by its item and by its name", function(t)
		for _, expected in ipairs(runes) do
			local rune = Spell(expected.item)
			t:truthy(rune, expected.name)
			t:equal(rune:name(), expected.name)
			t:equal(rune:runeId(), expected.item)
			-- The spells that make runes have no id. A rune without one would share their cooldown.
			t:equal(rune:id(), expected.id, expected.name)
			t:equal(rune:level(), numberInScript("runes/" .. expected.file, "level"), expected.name)
			t:equal(rune:magicLevel(), numberInScript("runes/" .. expected.file, "magicLevel"), expected.name)
		end
		t:truthy(Spell(3192) == Spell("FIREBOMB rune"), "a rune by its name")
		-- The spell that makes a rune often has the same name, and the spells come first.
		t:equal((Spell("sudden death rune"):words()), "adori gran mort")
	end)

	suite:test("a character is asked if it can cast a spell", function(t)
		local player = t:player()
		local known = {}
		for _, spell in ipairs(player:getInstantSpells()) do
			known[spell.name] = true
		end
		local refused = 0
		for _, expected in ipairs(instants) do
			local answer = player:canCast(Spell(expected.words))
			t:equal(answer, known[expected.name] or false, expected.name)
			refused = refused + (answer and 0 or 1)
		end
		-- No vocation has all of these spells.
		t:truthy(refused > 0, "a spell of another vocation")
		t:equal(player:canCast(Spell(3155)), nil, "a rune")
	end)

	suite:test("a spell takes its two groups by number and by name", function(t)
		-- Attack is 1, healing 2, support 3 and focus 7.
		local spell = Spell("instant")
		t:equal(spell:group(1, 2), true)
		local first, second = spell:group()
		t:equal(first, 1)
		t:equal(second, 2)
		t:equal(spell:group("support", "focus"), true)
		first, second = spell:group()
		t:equal(first, 3)
		t:equal(second, 7)
		t:equal(spell:group(1, 0), true)
		first, second = spell:group()
		t:equal(first, 1)
		t:equal(second, 0)
	end)

	suite:test("a registration refuses a spell without a function, without words or with used words", function(t)
		t:expectLog("Missing register word for spell with name Self Test")
		t:expectLog("Duplicate registered instant spell with words: exura,")
		t:expectLog("duplicate registered rune with id: 3155")
		t:main(function()
			local function answer()
				return true
			end
			local original, originalRune = Spell("exura"), Spell(3155)

			local spell = Spell("instant")
			spell:name("Self Test")
			spell:words("exura")
			t:equal(spell:register(), false, "without a function")
			spell:onCastSpell(answer)
			t:equal(spell:register(), false, "with the words of another spell")
			spell:words("")
			t:equal(spell:register(), false, "without words")

			-- Without a level, so the item of the rune does not change.
			local rune = Spell("rune")
			rune:name("self test rune")
			rune:runeId(3155)
			t:equal(rune:register(), false, "a rune without a function")
			rune:onCastSpell(answer)
			t:equal(rune:register(), false, "a rune for an item that has one")

			t:truthy(Spell("exura") == original, "the first spell stays")
			t:truthy(Spell(3155) == originalRune, "the first rune stays")
			t:equal(Spell("Self Test"), nil)
		end)
	end)

	suite:test("a spell refuses what is not a function", function(t)
		t:expectLog("[Spell::bindFunction] Failed to load event")
		t:main(function()
			t:equal(Spell("instant"):onCastSpell(5), false)
		end)
	end)
end)
