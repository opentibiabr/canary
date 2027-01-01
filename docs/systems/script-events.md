# Script events

A script can ask the server to call one of its functions when something happens. This guide is about two groups of these events:

- **Creature events**: something happens to a creature, such as a login, a death or a hit.
- **Global events**: something happens to the server, such as the start, a save, or a time of the day.

It explains when each event runs, what the function receives, what its answer does, and how the code is organized. The events of
`EventCallback` have their own page for the authors of scripts, the [Event Callback Usage Guide](../../data/scripts/eventcallbacks/README.md).
Here only their code is explained, in [Event callbacks](#event-callbacks).

The functions of an NPC, such as `npcType.onSay`, belong to the type of the NPC (`NpcType` in `src/creatures/npcs/npcs.hpp`). The
server calls them in the same way, with `ScriptFunction`. In `onThink`, `onMove`, `onDisappear` and `onCloseChannel`, an answer of
`true` skips what the server still has to do after the function, such as to walk and to talk in `onThink`, or to end the conversation
in `onCloseChannel`. The other functions run last, so their answer does nothing: in `onSellItem` the item is already sold.

The functions of a monster, such as `mType.onThink`, belong to its type too (`MonsterType` in `src/creatures/monsters/monsters.hpp`).
In `onThink`, `onAppear`, `onDisappear` and `onMove`, an answer of `true` skips what the server still has to do after the function, such
as to look for targets, or to let the spawn create the monster again when the one that disappears is the monster itself. The answers
of `onSay`, `onPlayerAttack` and `onSpawn` do nothing. The server also skips it when too many scripts are calling each other.

The actions of the items are explained in [Item actions](#item-actions), the commands of the chat in [Talkactions](#talkactions), what
happens when a creature steps on a tile or a player wears an item in [Movement events](#movement-events), the attacks with an item in
[Weapons](#weapons), and the spells in [Spells and runes](#spells-and-runes).

## Creature events

```lua
local event = CreatureEvent("ExampleDeath")

function event.onDeath(creature, corpse, killer, mostDamageKiller, lastHitUnjustified, mostDamageUnjustified)
	return true
end

event:register()
```

The name belongs to one event in the whole server. The first script that registers it wins, and the others are ignored without a log.

| Function | Arguments | The answer |
| --- | --- | --- |
| `onLogin` | player | False refuses the login. |
| `onLogout` | player | False refuses the logout when the player asks for it, and when the connection is lost: the server then tries again every 60 seconds. A forced removal ignores the answer. |
| `onAdvance` | player, skill, old level, new level | False stops the other events of this advance. |
| `onThink` | creature, interval | It does nothing. |
| `onPrepareDeath` | creature, killer, damage | False prevents the damage that would kill. |
| `onDeath` | creature, corpse, last hit killer, most damage killer, last hit unjustified, most damage unjustified | It does nothing. |
| `onKill` | creature, target, last hit | None. It is deprecated and writes a warning each time. Use `onDeath` of the creature that dies. |
| `onModalWindow` | player, window id, button id, choice id | None. |
| `onTextEdit` | player, item, text | False refuses the text. |
| `onHealthChange` | creature, attacker, primary value, primary type, secondary value, secondary type, origin | The first four numbers again, changed or not. |
| `onManaChange` | the same as `onHealthChange` | The first four numbers again, changed or not. |
| `onExtendedOpcode` | player, opcode, buffer | None. |

A killer or an attacker that does not exist is `nil`. A corpse that does not exist is a table with zeros, so `corpse` is never `nil`.

### Who runs them

- `onLogin`, `onLogout` and `onAdvance` run for every player, by the order of the names. Upper case comes before lower case.
- The others run only for the creatures that have the event. A creature receives it with `creature:registerEvent(name)`, or from the
  `events` list of its monster or NPC type. They run in the order in which the creature received them.

`creature:unregisterEvent(name)` takes the event away. It answers `true` also when the creature only had other events of the same kind.
Both methods answer `false` for a name that no script registered, and for an event that did not come back after a reload.

### Changes while the events run

| The script | What happens |
| --- | --- |
| gives an event to the creature, or takes one away | The events that already began to run do not change. The next hit, death or think step sees the change. |
| registers a new `onLogin`, `onLogout` or `onAdvance` | It runs in the same pass when its name comes after the name of the event that is running. |

### Health and mana

- In `onHealthChange` the values are never negative. The primary type tells if it is a healing or a damage, also in the return, and it
  counts for both values.
- `onManaChange` receives a loss as a negative value, and uses the values with the signs that the script returns.
- Each event receives the numbers that the event before it returned.
- A missing result is 0, so a function that returns nothing cancels the hit. When the function has an error, the numbers do not change.
- To block a hit on purpose, return `0, primaryType, 0, secondaryType`. A return of `onHealthChange` that does not have four numbers,
  or has a negative value, writes a warning with the name of the event and of the file, once for each event until the next reload. The
  page [Health change events](health-change-events.md) shows how to correct an old script.

## Global events

```lua
local event = GlobalEvent("ExampleInterval")

function event.onThink(interval)
	return true
end

event:interval(60000)
event:register()
```

| Function | It also needs | Arguments | When it runs |
| --- | --- | --- | --- |
| `onThink` | `event:interval(milliseconds)` | interval | Again and again, with this time between two runs |
| `onTime` | `event:time("06:30")` | a number without a meaning | Once per day, at this time of the local clock |
| `onStartup` | | | When the server starts, after the map and the spawns. A reload does not run it. |
| `onShutdown` | | | When the server stops, after `onSave` |
| `onSave` | | | Before each save of the server, also when it closes or stops |
| `onRecord` | | players online, old record | When there are more players online than ever |
| `onPeriodChange` | | light state, light level | When the day, the night, the sunset or the sunrise begins |

The time accepts `"6"`, `"06:30"` and `"06:30:15"`, with the hour up to 23 and the others up to 59. With any other text an error is
written, `time()` answers `false`, and the event does not change.

A name can be used once with an interval, once with a time, and once in all the other functions together. A second one writes a warning
and is ignored.

### The answer

- **`onTime`: an answer that is not true removes the event** until the scripts are loaded again. It also happens after an error, and
  when the function returns nothing, so always end with `return true`. The global save uses this when it stops the server.
- `onThink`: false writes an error, and the event continues.
- The others: the answer does nothing.

### Events that are late

The next run is counted from the moment that was planned, not from the moment of the last run. So after a stall of the server:

- an `onThink` that lost some runs does them later, one in each wake-up, until it is on time again. The event with the
  shortest interval may stay late by the same time, because its own wake-ups are a whole interval apart;
- an `onTime` that ran late may run late by the same time on the next days, when it is the only one.

An `onTime` adds 24 hours for the next day. When the daylight saving begins or ends, it is one hour off until the next reload.

## Rules for the author of a script

- **Always return a value** when the event has an answer. Nothing and `nil` are the same as `false`, so an `onLogin` without `return`
  refuses every player. Any other value, also 0 and an empty text, is `true`.
- An error in the script is written to the log, and the answer is `false`.
- Set the kind and the function before `register()`. Writing `function event.onDeath(...)` sets both. With `event:onDeath(callback)`
  the kind comes only from `event:type("death")`.
- `register()` answers `true` only for a new name. After a reload the answer of a creature event is `false`, and this is normal.
- `register()` answers `false` without a function. When the function given to an `on...` method is not a function, the event has none,
  even if it had one before.
- `event:interval()` joins the bits of the values when it is called twice: 1000 and then 500 is 1020. Call it once.
- Do not call `event:interval()` after `event:time()`. The event would never run.
- An event that is registered while the server runs may wait for the next wake-up of its group. With one `onTime` per day, a new
  `onTime` can wait until then.
- At most 16 scripts can call each other. After this, the function is not called, an error is written to the log and the answer is
  `false`.

## Reload

`/reload scripts` takes the function of all the creature events and forgets all the global events. Then the scripts are loaded and
register their events again.

- A creature keeps its creature events. They run the new function, and the creature does not have to register again.
- A creature event that no script registers again does not run, and it never refuses anything. It works again after a script registers
  the same name with the same kind.
- A creature event that comes back with another kind stays without a function, until a script registers it with the old kind or the
  server restarts.
- The intervals begin again from zero.

A script can reload the scripts while an event runs. The rest of its own function still runs. After it:

- in `onThink` and `onTime`, the pass ends. The new events have their own wake-up;
- in `onStartup`, `onShutdown` and `onSave`, the new events whose names come after the current one still run;
- in `onRecord` and `onPeriodChange`, the old events that did not run yet still run.

## How the code is organized

| File | Contents |
| --- | --- |
| `src/lua/scripts/script_function.*` | `ScriptFunction`: one function of a script. It is the only place that calls it, for both groups, for the functions of the monsters and the NPCs, for the event callbacks, for the item actions, for the movement events, for the talkactions, for the weapons and for the spells. |
| `src/lua/creature/creatureevent.*` | `creatureEventKinds`: the table of the kinds. `CreatureEvent`: one event, with one `execute` function for each kind. `CreatureEvents`: all of them, and the passes of login, logout and advance. |
| `src/lua/creature/creature_event_subscriptions.*` | `CreatureEventSubscriptions`: the events that one creature has |
| `src/lua/global/globalevent.*` | `globalEventKinds`: the table of the kinds. `GlobalEvent`: one event. `GlobalEvents`: the two schedulers and the events of the other occasions. |
| `src/lua/global/global_event_scheduler.*` | `GlobalEventScheduler`: the events that run when their moment comes, and their only wake-up. It is used once for the intervals and once for the times of the day. |
| `src/lua/functions/events/creature_event_functions.*`, `global_event_functions.*` | The methods for Lua |

- `ScriptFunction` has three forms of call: with a yes or no answer, without an answer, and with a fixed number of results that the
  caller reads. The message for "too many nested calls" is built only when it is written.
- An event in `CreatureEvents` is never removed, because the creatures keep the same object. That is why a reload is simple for them.
- The two schedulers differ only in their `Rules`: the clock, the time between two runs, the limits of the wait, and what an answer of
  false does.
- A scheduler has one pending wake-up at most. When a script registers an event while the scheduler runs, the new event asks for a wake-up in
  50 milliseconds, and the end of the pass does not ask for another one.
- The wake-up keeps a weak reference to the scheduler, so it does nothing after the scheduler is gone.

### Why it is organized this way

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| One table of kinds for the words, the methods and the numbers | A new kind is one row, and the compiler checks that none is missing. | A search by word compares up to twelve texts. It happens only while the scripts load. | With hundreds of kinds, a map. |
| The registry also keeps the events separated by kind | A login visits a few events, and not all the creature events of the server. | A second pointer and name for each event, and the kind of a registered event changes only through the registry. | If all the kinds ran for every player, one list would be enough. |
| After each function the next event is searched by name | A script can register, change and clear events while they run. | One search in a small ordered map after each function, which is much less than the call to Lua. | A copy of the list, when new events must not run in the same pass. |
| The events of a creature are a pointer to a list, with a set of the kinds beside it | Most questions are about a kind that the creature does not have, and most creatures have few events. | One more allocation for the first event of a creature. | If most creatures had many events of each kind, one list for each kind. |
| The selection of the events of a creature is a copy | A script can change the events of the creature while they run. | One allocation, only when there is an event to run. | |
| One scheduler class with a table of rules | The wake-up, the order and the changes while it runs are written and tested once. | A few calls through pointers in each wake-up. | If the two schedulers become very different, two classes. |

### Cost of the questions

| Question | Cost |
| --- | --- |
| The events of a kind that a creature does not have | One comparison of bits, without memory |
| The events of a kind that a creature has | A visit to the events of that creature and one allocation |
| Login, logout and advance | Only the events of that kind, with one search by name for each |
| An event by name | A search in an ordered map |
| A wake-up of a scheduler | A visit to all the events of that scheduler |

## Event callbacks

| File | Contents |
| --- | --- |
| `src/lua/callbacks/event_callback.*` | `EventCallback`: one callback of a script, with its event, its priority and its `ScriptFunction` |
| `src/lua/callbacks/events_callbacks.*` | `EventsCallbacks`: the callbacks of each event, the three ways to raise an event, and the subscribers in C++ of the [extensions](extensions/system-contract.md) |

The call of an event says what the script can change: only the arguments given with `std::ref`.

- **A number** is replaced by the result of the script that has its place. When this result is not a number, the argument stays.
- **A `CombatDamage`** goes as a table, and the script changes the fields of this table. The result of the function does not replace it.
  The fields are read back after the function, also when it had an error. The compiler refuses a `CombatDamage` without `std::ref`.

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| One list for each event, in an array | The server asks for events without callbacks all the time, and this is one look in the array. | A pointer for each event, also for the ones without callbacks. | With thousands of events, a map. |
| A list never changes. A registration makes a new one, and a running event keeps its own. | A script can register callbacks and reload the scripts while the event runs. | A copy of a short list for each registration, and one count of references for each event that has callbacks. | If callbacks were registered all the time, a list that can change. |
| The number of results is known when the server is compiled | The results are read from the stack of Lua, without memory for a list of them. | One small function for each form of call. | If the scripts decided how many results there are. |
| The callback keeps the `ScriptFunction` as a value | One call has one way through the code, the same of the other events. | | |

Against the code before it, in a benchmark of only the calls with an empty script function:

| Operation | Before | Now |
| --- | --- | --- |
| Event without callbacks | 2.5 ns | 2.0 ns |
| Callback that answers true | 285 ns | 232 ns |
| Callback that answers a reason | 364 ns | 357 ns |
| Callback with 2 numbers that the script can change | 437 ns | 358 ns |
| Callback with 6 numbers that the script can change | 560 ns | 424 ns |
| Callback with the table of the damage | 1132 ns | 1100 ns |

## Item actions

```lua
local lever = Action()

function lever.onUse(player, item, fromPosition, target, toPosition, isHotkey)
	return true
end

lever:id(2772)
lever:register()
```

An action (`src/lua/creature/actions.*`) runs when a player uses an item, alone or with a target.

| | Use | Use with |
| --- | --- | --- |
| `target` | Never there | The creature or the item, or nothing when the place is empty |
| `toPosition` | The same as `fromPosition` | The place of the target |
| When the function does not answer true | A bed, a container or a text is used as usual. Any other item cannot be used. | The item cannot be used |
| When the action lost its function | The function is skipped, without an error | An error of the script, and the item cannot be used |

- **A target that is not there is a table, not nil**: its `uid`, `itemid`, `actionid` and `type` are 0, and it has no methods. So
  `if not target` never finds it. Ask for `target.itemid == 0`.
- An action uses only the first kind of key that registers something, in this order: `id`, `uid`, `aid`, `position`.
- The first action of a key keeps it. Another one for the same key writes a warning, but its `register()` also answers `true`: the
  answer only says that the action has a function.
- To find the action of an item, the server first asks the [world layers](world-layers.md). Then it looks at the place of the item, its
  unique id, its action id and its id, in this order.
- A rune is also an action, but its function belongs to the spell. That is why a rune is cast only by "use with".
- The time of a use is the same as before `ScriptFunction`: about 1.1 µs for a whole use with an empty script, 0 to 3% less than before.

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| The action keeps a `ScriptFunction` | The call, its errors and its limit are the same of the other scripts. | | |
| A small type of the actions, `UseTarget`, puts the target in the stack | The scripts read the fields of the target without a check, and for `ScriptFunction` a missing object is nil. | One more type, which only the actions use. | If other scripts needed the same table, an argument of `ScriptFunction`. |
| One function registers the four kinds of keys | The rule of the first one and the warning are written once. | Each kind gives the text of its own warning. | If the rules of the kinds become different. |

## Movement events

```lua
local tile = MoveEvent()

function tile.onStepIn(creature, item, position, fromPosition)
	return true
end

tile:id(426)
tile:register()
```

A movement event (`src/lua/creature/movement.*`) runs when a creature steps, when an item is put on a tile or leaves it, and when a player
wears an item or takes it off.

| Function | Arguments | An answer that is not true |
| --- | --- | --- |
| `onStepIn`, `onStepOut` | creature, item, position, last position of the creature | The items of the tile after this one do not run. The step is not undone. |
| `onEquip` | player, item, slot, isCheck | The player cannot wear the item |
| `onDeEquip` | player, item, slot, isCheck | The item is taken off, but the weight, the light and the stats that the player sees are not updated. Only an item that goes to the stash stays in its place, without its bonus. |
| `onAddItem` | moved item, item of the tile, position | The items of the tile after this one do not run |
| `onRemoveItem` | moved item, position | Nothing |

- **The last position is not always the tile before.** The script of a teleport runs when the creature is already at the destination, and
  a login is also a step. A monster can already be on another tile when its script runs.
- **In a step event of a position the item is a table, not nil**: its `uid`, `itemid`, `actionid` and `type` are 0. Its answer does not stop
  the items of the tile.
- **`onEquip` runs twice.** First the server asks if the player can wear the item, with `isCheck` true, and then it runs again with false.
  Give something to the player only when `isCheck` is false.
- The bonus of the item comes before the script, so an answer of false with `isCheck` false does not take it away. The script does not run
  when the player does not have the level, the vocation or the premium account that the event asks for.
- When the item has another form while it is worn, the form changes before the script. The `item` that the script receives can then be the
  old one, which is in no place anymore. Use `player:getSlotItem(slot)`.
- `onAddItem` belongs to the item that is on the tile, and `onRemoveItem` to the item that leaves. An `onAddItem` with a position never
  runs. When an item changes its id on a tile, `onRemoveItem` can run while the item is still there, so compare the positions.
- An event uses only the first kind of key that registers something, in this order: `id`, `uid`, `aid`, `position`.
- To find the event of an item, the server first asks the [world layers](world-layers.md). Then it looks at its unique id, its action id
  and its id, in this order. For what a player wears it looks only at the action id and the id, and the slot must be right.
- A key has one event of each kind. Another one writes a warning, and only this key is refused. Two `onEquip` of one item can wait for
  different slots, and then the first one with the slot of the item runs. The events of `items.xml` are always before the ones of the
  scripts, so **an `onEquip` with an item id never runs when `items.xml` has an event for the same id and slot**.
- `slot()` does nothing before the type is `equip` or `deequip`. Write `function event.onEquip(...)` or `type("equip")` first.
- Without a function, `register()` accepts only item ids, and the event does what the server does by itself, such as the bonus of an item.
- `register()` answers `false` without a type, when none of the keys is free, and when the function that the event received is not a
  function.
- A script can use `/reload` while it runs. The rest of its function still runs, and the next items of the tile use the events that are
  there at that moment.

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| One index for each kind of event and each kind of key | Every step of every creature asks for an event, and most events are of the equipment. A step does not search among them, and an index without events is not even asked. | 32 small tables. | If most questions were about all the kinds of one key. |
| The search returns its own reference to the event | A script can remove all the events while its event runs. The lists can then change in their place. | One count of references for each event that is found. | If the server went over a list while its events run, a list that never changes. |
| One function registers the four kinds of keys | The order, the first group that works and the warnings are written once. | | If the rules of the kinds become different. |
| The kind of the event chooses its native function, by a plain pointer | `items.xml` and the scripts get the same function without a second table, and the call counts no references. | A native function cannot keep data of its own. | If a kind needed more than one native function. |
| An event whose function is not a function stays a scripted one, and it is refused | Without this it would look like an event without a script and give the bonus of the item. | One more field. | |
| `WornItemBonus` (`src/creatures/players/components/worn_item_bonus.*`) gives and takes the bonus of a worn item with the same code | What an item gives is also what it takes away, except a percentage, which counts each time from what the player has at that moment. With two copies, a new bonus could be added to only one of them. | A direction, 1 or -1, goes through the code. | If to take a bonus away needed other steps than to give it. |

## Talkactions

```lua
local position = TalkAction("/pos", "!pos")

function position.onSay(player, words, param, type)
	return true
end

position:separator(" ")
position:groupType("gamemaster")
position:register()
```

A talkaction (`src/lua/creature/talkaction.*`) runs when a player writes one of its words at the beginning of any text, in any channel,
also when the player is muted. `words` is the whole text, `param` is what comes after the word, and `type` is how it was said.

- **Always return true when the command did its work.** With `false`, nothing, or an error, the text goes to the next talkaction of the
  same word, then to the spells, and then everybody reads it in the chat. Only a text with `/` of a character of a group with access
  is never said.
- The word is what comes before the first space, tab or line break, with the same upper and lower case. A word with a space inside
  never runs.
- `separator(" ")` lets the command have a parameter, without the spaces before it. **With any other separator, and without calling it,
  the command runs only without a parameter.** A text with one is not for this talkaction.
- `groupType` is compared with the type of the account, not with the group of the character. A text of a player who cannot use the
  command goes on as if the command did not exist.
- `register()` answers `false` without a function, without a group, and when another talkaction already has exactly the same words. Only
  the missing group has a message in the log.
- A word can be in more than one talkaction. They run by the order of their names, which are all their words in one text (`/pos, !pos`),
  until one answers `true`.
- A change of the function, the group or the separator counts at once, also after `register()`.
- A script can register talkactions and use `/reload` while it runs. The text that is being read still goes only to the talkactions
  that were there before.

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| The talkactions are found by the first word of the text | Every text of every player asks for them, and almost none is a command. | One more table, with an entry for each word. | For commands without a space after them, such as `/x10`, another search. |
| The list of a word never changes, and a registration makes a new one | A script can register or remove all of them while the server reads the list. | A copy for each registration, which happens only while the scripts load. | |

## Weapons

```lua
local combat = Combat()
combat:setParameter(COMBAT_PARAM_TYPE, COMBAT_PHYSICALDAMAGE)
combat:setParameter(COMBAT_PARAM_BLOCKARMOR, true)
combat:setFormula(COMBAT_FORMULA_SKILL, 0, 0, 1, 0)

local arrow = Weapon(WEAPON_AMMO)

function arrow.onUseWeapon(player, variant)
	return combat:execute(player, variant)
end

arrow:id(3449)
arrow:attack(27)
arrow:action("removecount")
arrow:ammoType("arrow")
arrow:maxHitChance(100)
arrow:register()
```

A weapon (`src/items/weapons/`) says how a player attacks with an item. Most of them come from `items.xml` and have no script. Only the
function `onUseWeapon` makes a weapon scripted, and then it takes the place of the damage and of its effects.

| Attack | What `variant` has |
| --- | --- |
| Hit | The id of the creature: `variant:getNumber()` |
| A shot that misses | The place where it lands: `variant:getPosition()` |

- **The answer of the function does nothing.** After it, also after an error, the attack gives its skill and takes the mana, the health,
  the soul and the item. The server does no other damage.
- With `onUseWeapon(value)`, when the value is not a function, the weapon is still scripted: each attack writes an error, does no damage
  and has its costs.
- A level that is too low with `wieldUnproperly(true)` takes half of the damage, and so does a magic level. The server does not tell it
  to the script, and `combat:execute` does the whole damage.
- `vocation(name)` with a name that does not exist gives no error, and it counts as the player without a vocation. When all the names of a
  weapon are wrong, no other vocation can attack with it.
- The cleave of a melee weapon hits the creatures at both sides before the target. It never calls the script, and with a script the ones
  at the sides are not hit.
- Call `id()` before the methods that change the item, such as `attack`, `range`, `hitChance` and `shootType`. They write in the item of
  the current id, and `/reload items` reads these values from `items.xml` again. Only the type, the level, the magic level and the text of
  the vocations of the weapon come back.
- One item has one weapon, and **the last one that registers wins, without a warning**. When the server starts, the order is
  `items.xml`, the scripts of `data`, and the scripts of the data pack. After `/reload scripts` it is the opposite, and after
  `/reload items` the weapon of `items.xml` wins. So change the original script of an item, and do not register a second one.
- With a bow or a crossbow the weapon is the one of the ammunition. The bow gives its range, its level and vocation, its attack and its
  hit chance. Its costs are never paid, but without enough mana, health or soul for them the player cannot shoot.
- `breakChance` comes before `action`. A weapon that breaks is not moved to the floor.

| File | Contents |
| --- | --- |
| `src/items/weapons/weapons.*` | `Weapons`: the weapon of each item. `Weapon`, with `WeaponMelee`, `WeaponDistance` and `WeaponWand`: what an item asks for, costs and does. |
| `src/items/weapons/weapon_attack.*` | `WeaponAttack`: one attack that passed its check, with its steps: the hit or the miss, the costs |
| `src/items/weapons/weapon_formulas.*` | `WeaponFormulas`: the numbers, such as the limits of the damage and the hit chance, without a player |

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| An attack is an object that lives only while the attack runs | The steps share the item, the bow and the percent of the damage, and the weapon itself does not change. | | |
| The attack looks for the costs again after the script | The script can change the mana, the item and the player. | The cost is counted twice, once to check and once to pay. | If no script ran in an attack. |
| The formulas are functions of numbers | The numbers are tested by hand, without a player. | The caller collects the numbers. | |
| `items.xml` and the scripts have one way to register | Both give the same item. | | |
| The creatures of a side are copied before the first hit on it | A script can remove or move a creature while it is hit. The ones that left are not hit. | One allocation for each side with creatures, and only with a cleave. | |
| The worn items are visited without a list of them | Each shot asks twice for the perfect shot, and each melee attack asks for the cleave. | A list only when an item loses a charge. | |

## Spells and runes

```lua
local combat = Combat()
combat:setParameter(COMBAT_PARAM_TYPE, COMBAT_HEALING)
combat:setParameter(COMBAT_PARAM_AGGRESSIVE, false) -- an aggressive combat does nothing to its own caster
combat:setFormula(COMBAT_FORMULA_LEVELMAGIC, 0, 20, 0, 30)

local spell = Spell("instant")

function spell.onCastSpell(creature, variant)
	return combat:execute(creature, variant)
end

spell:name("Example Healing")
spell:words("exura example")
spell:id(9001)
spell:group("healing")
spell:cooldown(1000)
spell:groupCooldown(1000)
spell:level(8)
spell:mana(20)
spell:isSelfTarget(true)
spell:isAggressive(false)
spell:register()
```

A player casts an **instant spell** by its words, and a **rune** by using its item with something. `Spell("rune")` makes a rune, with
`runeId(item)` in the place of the words. The function receives the creature, the `variant` and, only for a rune, if a hotkey used it.
Monsters cast the same spells, by their name in the file of the monster, without checks, costs and cooldowns.

For a rune, `variant` has the id of the creature that the item was used on with `needTarget(true)`, else the place. For an instant
spell, the first line that fits wins:

| Instant spell | What `variant` has |
| --- | --- |
| `optionalTarget(true)` | The place that the client sent, or the place of the attacked creature, or of the player |
| `isSelfTarget(true)` | The id of the player |
| `needTarget(true)` or `needCasterTargetOrDirection(true)` | The id of the creature: the player named in the parameter with `hasParams(true)`, else the attacked one. Without a creature, the second one gives the place ahead |
| `hasParams(true)` | The parameter, as a text |
| Any other | The place of the player, or the one ahead with `needDirection(true)` |

- **Answer `true` when the spell did something.** When the function answers `false`, nothing or `nil`, or has an error, the spell has no
  cooldown and takes no mana and no soul. Any other value counts as `true`. The player does not say the words, and sees only the messages that the script sends.
- The cost is counted after the cooldowns start and after the script, so what the script changes counts.
- The longest words that fit the text win, in small or capital letters. When they refuse the rest of the text, no shorter spell takes it:
  with `exura` and `exura gran`, the text `exura gran x` is only chat.
- A parameter is one word, or a text between quotes: `exura sio "Two Words"`.
- Give an `id` to each spell. The cooldown of a spell belongs to its id, so the spells without one share the same cooldown.
- Two spells cannot have the same words, and two runes cannot have the same item. The first one stays, and the second one writes a warning.
- With `toggleLearnSpells` on, the vocations of an instant spell are not checked, because the player has to learn it.
- With `needTarget(true)` and `hasParams(true)`, a player who is not found by the name still starts the cooldowns. With
  `needCasterTargetOrDirection(true)` the spell is cast at the place ahead.
- A vocation that does not exist in `vocation(...)` counts as the player without a vocation.

| File | Contents |
| --- | --- |
| `src/creatures/combat/spells.*` | `Spells`: the registered spells and how to find them. `Spell`, with `InstantSpell` and `RuneSpell`: what a spell asks for and costs. `CombatSpell`: an attack or a defense written in the file of a monster |
| `src/creatures/combat/spell_cast.*` | `SpellCast`: one cast of a player, with its steps: the checks, the target, the script, the costs |
| `src/creatures/combat/spell_formulas.*` | `SpellFormulas`: the numbers, such as the mana and the cooldowns, and how a text is matched with the words, without a player |

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| A cast is an object that lives only while the cast runs | A spell and a rune have the same checks and the same costs, and only the target is different. | | |
| A check returns the reason of its refusal, and one function sends it | The order of the checks can be read from top to bottom, and no message is forgotten. | | |
| The cast owns the spell | A script can reload the scripts while it runs, and then the server has other spells. | | |
| Indexes by name, by id and by the first letter of the words | Each message of the chat is compared with the words, and each damage with the Wheel of Destiny looks for a spell by its name. | A change of the name, the words or the id of a registered spell builds the indexes again. | With few spells. |
| The formulas are functions of numbers | The numbers are tested by hand, without a player. | The caller collects the numbers. | |

## Adding a kind of creature event

1. Add the value to the end of `CreatureEventType_t` in `src/lua/lua_definitions.hpp`. The set of kinds of a creature has room for
   numbers up to 31. Register the value for the scripts in
   `src/lua/functions/core/game/lua_enums.cpp`.
2. Add its row to `creatureEventKinds`, and use the new value in `hasOneRowPerCreatureEventKind` in `creatureevent.cpp`.
3. Add its `execute` function to `CreatureEvent`, with the form of call that it needs, and call it from the server with the events of
   `getCreatureEvents`. An event for every player needs a function in `CreatureEvents` instead, like `playerLogin`.
4. Register the method in `creature_event_functions.cpp`, with a documentation block, and generate the
   [Lua API documentation](lua-api-docgen.md).
5. Add the name to the CreatureEvent part of `data/libs/functions/revscriptsys.lua`.
6. Add it to the tests in `tests/unit/lua/` and to the table of this guide.

A kind of global event is the same, with `GlobalEvent_t`, `globalEventKinds` and `global_event_functions.cpp`. An occasion without
arguments needs only a function like `GlobalEvents::save`.
