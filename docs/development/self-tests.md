# Server self tests

The self tests run inside a real server: its map, its scripts, its database and its clock. They check what a unit test cannot see,
such as a condition that must end by itself or an event that a script receives. Nobody has to play: the tests create monsters, use
them and remove them.

Use a [unit test](../../tests/README.md) for code that works alone, and a self test for what needs the server.

## In the game

Only a god can use the command.

| Command | What it does |
| --- | --- |
| `/selftest` or `/selftest all` | Runs every suite, except the ones on demand |
| `/selftest conditions, vocations` | Runs only these suites |
| `/selftest raids, chat, reload` | Runs the suites on demand |
| `/selftest full` | Runs every suite, also the ones on demand |
| `/selftest list` | Shows the suites |
| `/selftest all force` | Runs also while other players are online |

Without `force`, the command refuses to run while other players are online, because the tests put monsters near a temple. Run them in
a test server.

The suites on demand load parts of the server again, and every player sees some of what they do. So they follow the rules of `/reload`:
they need `allowReload = true` in `config.lua`, and the command saves the server before it starts them.

The result of each test goes to the player and to the log of the server:

```text
[selftest] START tests=42 suites=conditions,vocations,raids
[selftest] PASS conditions > delayed damage waits for the first interval (1844 ms)
[selftest] SKIP raids > two raids do not run at the same time: the server is running another raid
[selftest] FAIL vocations > a player changes vocation (0 ms): vocations.lua:112: by name: expected true, got false
[selftest] DONE passed=40 failed=1 skipped=1
```

Nothing of `data/selftest` is loaded with the server. The command reads the files each time, so an edited suite does not need a
reload. A new version of the command itself needs `/reload scripts`.

## In the CI and on your machine

The build of Linux runs all the suites with `data-canary` in the release build, except in a pull request that changes only
`data-otservbr-global`. The debug build also runs them, except in a pull request that changes only the data packs. The same command
works on any machine with Python 3.10 or newer, a compiled server, a `mysql` client and a MySQL or MariaDB server. From the root of
the repository:

```bash
python .github/scripts/smoke_test_canary.py --binary-path ./canary --self-tests --self-tests-timeout-seconds 900 \
  --db-port 3306 --db-user root --db-password root --db-name canary_selftest \
  --login-port 7271 --game-port 7272 --status-port 7271
```

A build with `TOGGLE_BIN_FOLDER=ON`, as in the CI, puts the server in `build/linux-release/bin/canary`.

The script **deletes and creates** the database of `--db-name`, so give it a name that nothing else uses. It writes a temporary
`config.lua`, starts the server, waits for the report, stops the server and restores the `config.lua` that was there.

This server has other rates than 1 for the skills, the speed of the attack and the regeneration. They are in `CONFIG` of
`server_self_tests.py`. With 1, a test cannot see a rate that is ignored or applied twice.

| Option | Meaning |
| --- | --- |
| `--self-tests` | Runs all the suites, also the ones on demand |
| `--self-tests conditions,vocations` | Runs only these suites |
| `--self-tests-timeout-seconds 180` | The limit for the whole report |

It ends with an error when:

- a test fails, or is skipped for another reason than the need of a client,
- the report does not reach its last line, or its last line counts other results than the log has,
- the log has a warning or an error that no test announced.

If the server stops, the message has the tests that were running.

## Write a suite

A suite is a file in `data/selftest/suites`, and its name is in the list `suiteFiles` of `data/selftest/runner.lua`.

```lua
SelfTest.suite("example", { description = "what the list shows" }, function(suite)
	suite:test("a poison ends", function(t)
		local monster = t:monster()
		local poison = Condition(CONDITION_POISON)
		poison:addDamage(2, 1000, -10)

		t:equal(monster:addCondition(poison), true)
		t:equal(monster:getHealth(), 990, "the first hit happens at once")
		t:waitUntil("the condition ends", 15000, function()
			return not monster:getCondition(CONDITION_POISON)
		end)
	end)
end)
```

The name of a test has one line and cannot have `: `, because that ends the name in the report.

| Option | Of | Meaning |
| --- | --- | --- |
| `description` | suite | The text of `/selftest list` |
| `onDemand = true` | suite | `all` leaves it out, and the command asks for `allowReload`. For what disturbs a server, such as a reload. |
| `exclusive = true` | suite or test | Nothing else runs at the same time. For a test that changes something global. |
| `timeout` | test | The limit in milliseconds. The default is 30000. |

The options are the second argument, and they can be left out.

### Checks

The last argument is an optional explanation, which appears in the report.

| Function | Passes when |
| --- | --- |
| `t:equal(actual, expected)`, `t:notEqual(actual, unwanted)` | The values are, or are not, the same |
| `t:near(actual, expected, tolerance)` | The difference is not above the tolerance |
| `t:truthy(value)`, `t:falsy(value)` | The value is anything but false and nil, or is one of them. As always in Lua, 0 is truthy. For exactly true, use `t:equal(value, true)`. |
| `t:contains(container, value)` | The list has the value, or the text has the other text |
| `t:raises(action, text)` | The function raises an error with this text |
| `t:fail(message)` | Never |
| `t:skip(reason)` | It ends the test without a result. In the CI this is an error. |

### Time

`t:sleep(milliseconds)` lets the server work and then continues in the next line. `t:waitUntil(description, limit, condition)` asks
again and again, and returns the value of the condition when it is true. Prefer it: a fixed sleep fails in a slow machine or wastes
time in a fast one. To check that something happens once per interval, write the times in a list and use
`t:waitForPace(times, interval)`: to wait for the third time also passes when it is too slow or too fast.

The waits and the limits count the time that the server works. When the machine stops for some seconds, the pause counts as half a
second, so a test does not fail because of it. `systemTime()` is the real clock.

Up to 24 tests run at the same time, each one with its own monsters. A Lua loop that never sleeps stops the whole server, and no
limit can end it.

### Subjects

| Function | What it gives |
| --- | --- |
| `t:monster(options)` | A monster on its own free tile, out of the protection zone. The default is a dummy with 1000 of health, a speed of 100, no defense and no attack. The options are `name`, `health`, `position`, `fighter` and `boss`, for a dummy with a reward chest. A monster with a `name` keeps its own health. The monster and its corpse are removed at the end. |
| `t:removeCorpseLater(position, corpseId)` | For a monster that the test did not create with `t:monster`: removes its corpse at the end. Call it before the monster dies |
| `t:player()` | A new copy of a sample character of `schema.sql`, which is not in the game. What a test changes in it is not saved. |
| `t:place()` | A free position that no other test uses |
| `t:tileNextTo(position, except)` | A free tile next to a position, other than `except` |
| `t:caller()` | The player who used `/selftest`. Without one, as in the CI, the test is skipped. It is the only skip that the CI accepts. |
| `t:hurt(monster, damage, attacker)` | Fire damage at once. Without the attacker, the damage has no owner. It returns the damage that arrives, before the server cuts the decimals. |
| `t:waitForDeath(monster)` | Waits until the monster is removed, which happens a little after its last damage |

Two normal monsters cannot hurt each other. A monster with `fighter = true` can hurt the others, so use it as the attacker of `t:hurt`.

The character of `t:player()` is not on the map. Skills, bonuses, levels and vocations work. Time does not pass for its conditions,
`Player(id)` does not find it, and **to hurt it stops the server**. Its `kv` and its house are the real ones, so do not touch them.
To load it writes in the database only what a login also creates: the date of the account, when it has none, and the line of the
character in `player_charms`.

The caller is the character of a person. Restore everything with `t:cleanup`.

### Cleanups

`t:cleanup(action)` runs the function when the test ends, also after a failure or a timeout, the last one first. Write it right after
the change that it undoes. A cleanup cannot sleep.

### Events

The server cannot remove an event, so a test does not register its own. These functions lend one to the test, and take it back at the
end. A failed check inside the function fails the test.

| Function | What it registers |
| --- | --- |
| `t:creatureEvent(eventName, action)` | A `CreatureEvent`, such as `onDeath`. It returns the name for `creature:registerEvent(name)`. |
| `t:eventCallback(eventName, action, priority)` | An `EventCallback`, such as `creatureOnTargetCombat`. The default priority is 0. |
| `t:globalEvent(interval, action)` | A `GlobalEvent` with `onThink`. `t:waitForPace(times, interval)` waits until it keeps the interval. |

```lua
local deaths = 0
monster:registerEvent(t:creatureEvent("onDeath", function(creature)
	deaths = deaths + 1
	return true
end))
```

An event callback, `onLogin`, `onLogout` and `onAdvance` run for everything in the server. Their function must look at who it is, and
answer as usual for the others.

For any other registration use `t:main`, because the body of a test is a coroutine and the server cannot register an event from one. It
runs a function out of the coroutine. Wrap the functions that the server calls with `t:callback`.

### Expected warnings

Any warning in the log fails the CI. When the test itself causes one, announce its text before: `t:expectLog("Vocation 65000 not
found")`. One announcement allows one line, and the CI also fails when that line does not appear.

### Good tests

- The name says the rule, such as `a refresh cannot end earlier`. The report must be clear without the code.
- Take the rules from the guide of the system, not from the code.
- Do not depend on values that a server can change, such as the rates or the numbers of `vocations.xml`. Read them from the
  configuration or from the file, and not from the function that the test checks.
- See the test fail once: put the defect of its name in the server, or replace a function in Lua.
- The server skips work when it is late. The time of the clock passes anyway, so do not expect an exact number of hits, gains or steps
  in a short time. A global event does the opposite: it runs the calls that it missed one after the other.
- The suite must work with both datapacks. The CI only uses `data-canary`, so prefer the real scripts of `data`, which both load.
- A test that finds a problem of the server is good. Fix the server, do not change the test.

## What each suite covers

| Suite | Covers | Does not cover |
| --- | --- | --- |
| `conditions` | Damage, its lists and its owner, duration and refresh, source and sub id, copies, haste and paralysis, outfit, invisibility, light, regeneration, absorb, bonuses of skills and stats, cooldowns | Messages and icons in the client, fear, fields, soul, mana shield, saving and loading, the time of the conditions of a player |
| `vocations` | Ids, names, promotions, costs of the levels, rates, change of vocation, gains of a level | The reader of the XML file and its wrong values, which have unit tests, the damage formulas, the Wheel of Destiny |
| `accounts` | The premium days that the website and the game change at the same time | Coins and the type of the account, which have unit and integration tests |
| `creature-events` | Registration by creature, order, `onThink`, `onHealthChange`, `onManaChange` with a gain, `onPrepareDeath`, `onDeath`, `onKill`, `onAdvance` | `onLogin`, `onLogout`, `onReconnect`, `onModalWindow`, `onTextEdit`, `onExtendedOpcode`, damage and mana loss of a player, unjustified kills |
| `event-callbacks` | Priority, order, repeated names, a registration inside an event, refusals, new values, outfit, combat, health drain, skill tries, experience, storage, zones, loot | The callbacks of parties, trades, moved items, looks, reports and the others that need a client |
| `global-events` | `onThink`: interval, failure, repeated names. Events without an interval, without a function or with a wrong time. | `onStartup`, `onShutdown`, `onSave`, `onRecord` and `onPeriodChange`, because to run them is to do these things |
| `actions` | The registration of an item action: without a function, or for an item that already has one | The use of an item, which needs a client. The unit tests cover the call and its arguments |
| `move-events` | A ring, an amulet and boots that a player wears, takes off and wears again: skill, form and regeneration. A trap: who steps on it, and to move it away. What a registration refuses | What happens when the time of a worn item ends, which `equipment` covers, the level and the vocation for an item, positions, unique ids and action ids. The unit tests cover the search of the event, its call and its arguments |
| `equipment` | An item that expires while a player wears it, or in the backpack: skills and speed. Who can wear the werewolf helmets and the energy ring | The conditions and the stats of an expired item, which have unit tests. Imbuements. To move an item, which needs a client |
| `map-items` | A dustbin, a teleport and a mailbox that receive an item | The delivery of a letter and of a parcel, which would change a character in the database and has unit tests |
| `weapons` | The type and the level of the arrows with a script and of items of `items.xml`, what a weapon refuses | An attack, which needs a player in the map. The unit tests cover the check, the shot, the script, the damage and the costs |
| `spells` | The spells of the scripts by name and by words, the runes by item and by name, which words win, what a registration refuses | To cast a spell or to use a rune, which needs a client. The unit tests cover the checks, the target, the script and the costs |
| `talkactions` | The talkactions of the scripts with their names and groups, what a registration refuses, what `!commands` shows | To say a command, which needs a client. The unit tests cover the search and the call |
| `scripts` | Real scripts of the data packs: the reward of a boss, an encounter, the familiar at level 200, the events that a login gives. Only with `data-otservbr-global`: an invulnerable monster, the white deer, White Pale | The other bosses and quests. The CI runs only `data-canary`, so run the others in a local server |
| `monsters` | `onSpawn`, `onAppear`, `onMove`, `onSay` and `onDisappear` of a monster | `onThink` and `onPlayerAttack`, which need a player near the monster. The unit tests cover their calls |
| `npcs` | `onAppear`, `onMove` and `onDisappear` of an NPC | `onThink`, `onSay`, `onCloseChannel` and the shop, which need a player near the NPC. The unit tests cover their calls, except the shop |
| `timers` | `addEvent` and `stopEvent`: arguments, their order, a call from a coroutine, a creature that becomes its id, a missing time or function | The conversion of items, how late a busy server runs them |
| `raids` (on demand) | Results of `Game.startRaid`, the monsters of one real raid, two raids at once, a reload in the middle | Raids that start by themselves, areas, scripts of raids, loot, what the players read |
| `chat` (on demand) | The channels of the file, who is not a member, the rules of the scripts of the channels, a reload | To open, close and talk with a client, private, party and guild channels |
| `reload` (on demand) | After `/reload scripts`: events, login events, the action of an item, the level of the arrows with a script (also after `/reload items`), the spells and the runes, the talkactions, monsters, NPCs, global events, event callbacks, movement events (also after `/reload items`), rates, and a daily event at its time. The outfits, the mounts and the familiars after their own `/reload` | A real login, the items of a player, the other types of `/reload` |

When you change the behavior of a system of this table, update its suite too.

## How it works

| File | Contents |
| --- | --- |
| `data/selftest/runner.lua` | The registry of the suites, the scheduler and the report |
| `data/selftest/context.lua` | What a test receives as `t` |
| `data/selftest/events.lua` | The events that a test registers |
| `data/selftest/suites/` | The suites |
| `data/scripts/talkactions/god/selftest.lua` | The command `/selftest` |
| `.github/scripts/server_self_tests.py` | The start of the tests in the CI and the reader of the report |
| `tests/lua/test_selftest_runner.lua`, `.github/scripts/test_server_self_tests.py` | The tests of the runner and of the reader, without a server |

- Each test is a coroutine. One timer wakes them every 100 milliseconds, starts the next ones and checks the limits.
- The lines of the report always have the level `info`. In the CI a line of the level `warning` or `error` is a problem of the server,
  and a failed test is a line `FAIL`.
- The monsters of the tests are registered in the first run, with the names `Self Test Dummy` and `Self Test Fighter`. They stay until
  the monsters are loaded again.
- An event of a test is a slot with a name such as `SelfTest onDeath #1`. A free slot changes nothing, and the next test that needs the
  same event uses it. So many runs do not add events, and `/reload scripts` removes them all.
