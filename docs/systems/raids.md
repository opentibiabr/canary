# XML raids

A raid is a list of steps that the server does one after the other: a text for every player, a monster, monsters in an area, or
a script. This guide explains the files, what the server does with them, how the code is organized and how to extend it.

There is another kind of raid, which is written only in Lua with the class `Raid`. The two do not know each other. What they
share is the marks on the map of the client.

## The files

The files are in the folder `raids/` of the data pack (`dataPackDirectory` in `config.lua`). The list is `raids/raids.xml`:

```xml
<raids>
	<raid name="Orcs" file="thais/orcs.xml" interval2="1440" margin="120" repeat="yes" />
</raids>
```

| Attribute | Required | Meaning |
| --- | --- | --- |
| `name` | Yes | The name for `Game.startRaid` and `/raid`. The case does not matter. |
| `file` | No | The file of the raid, inside `raids/`. Without it, the server uses `<name>.xml` and logs a warning. |
| `interval2` | Yes, above 0 | In minutes. On average, the raid is chosen once in this time. |
| `margin` | No | In minutes. How long after the end of the last raid, of any name, this one can be chosen. Without it, the server uses 0 and logs a warning. |
| `repeat` | No | Without it, the periodic check chooses the raid only once. |

The file of a raid has its steps:

```xml
<raid>
	<announce delay="1000" type="event" message="Orcs are coming!" />
	<singlespawn delay="5000" name="Orc Warlord" x="100" y="200" z="7" />
	<areaspawn delay="5000" radius="10" centerx="100" centery="200" centerz="7">
		<monster name="Orc" amount="5" />
		<monster name="Orc Spearman" minamount="2" maxamount="4" />
	</areaspawn>
	<areaspawn delay="9000" fromx="90" fromy="190" fromz="7" tox="110" toy="210" toz="7">
		<monster name="Orc" amount="5" />
	</areaspawn>
	<script delay="12000" script="orcs.lua" />
</raid>
```

`delay` is required in every step. It is the time after the start of the raid, in milliseconds, and it is at least 1000.

| Step | What it does |
| --- | --- |
| `announce` | Sends `message` to every player and to the Discord webhook. The type is `event`, `default`, `warning`, `description`, `smallstatus` or `redconsole`. Without a known type it is `event`, with a warning. |
| `singlespawn` | Creates one monster in an exact place. |
| `areaspawn` | Creates groups of monsters, each monster in a random place of the area. The area is a center with a `radius`, or two corners. With `radius`, the corners are ignored. |
| `script` | Calls the function `onRaid()` of a file in `raids/scripts/`. |

When something is wrong, the server logs it and leaves out only that raid or that step. When one monster of an `areaspawn` is
wrong, the whole step is left out.

In the file of a raid, a step with another element name is ignored without a log. In `raids.xml` and inside an `areaspawn` the
element name is not checked: every element is read as a raid or as a monster. To turn a raid off, put it in a comment or remove it.

## What the server does

- **Periodic check**: once per minute, if no raid is running, the server goes through the list in the order of the file. It
  draws for each raid whose margin passed, and it stops at the first one that wins. With an interval of N minutes the chance is
  one in N, so a raid with an interval of 1 always wins and hides the ones after it.
- **Only one at a time**: a second raid cannot start while one runs, not even by name.
- **Steps**: each step waits for the difference to the time of the step before it, and at least one second. Steps with the same
  time are done in the order of the file.
- **End**: a raid ends after its last step, or when a step fails. The margin of all the raids counts from there,
  and before the first raid it counts from the start of the server or the last reload. The monsters stay in the game.
- **By name**: `Game.startRaid(name)` starts the first raid with that name at once. It does not look at the interval, the margin
  or the periodic check. It returns `RETURNVALUE_NOERROR`, `RETURNVALUE_NOSUCHRAIDEXISTS` or
  `RETURNVALUE_ANOTHERRAIDISALREADYEXECUTING`.
- **Reload**: `/reload raids` stops the raid that is running, without a log, and reads all the files again. When `raids.xml`
  cannot be read, no raids are left until the next reload.
- **Disabled**: with `disableLegacyRaids = true`, no raid is loaded and the check does not start. The server reads this key only
  when it starts.

### When a step fails

| Step | It fails, and the raid ends, when |
| --- | --- |
| `announce` | Never |
| `singlespawn` | The monster does not exist or cannot be placed |
| `areaspawn` | A monster does not exist. The ones that are already in the game stay. |
| `script` | `onRaid` has an error, or does not return a true value |

### Surprising, but intended

- A script without `return true` ends the raid. A function that returns nothing counts as a failure.
- An `areaspawn` can place fewer monsters than it says. Each monster has 10 tries to find a tile that exists, is not blocked, has
  no creature and is outside a protection zone. After that it is left out without a log. A `singlespawn` checks none of this,
  only that the tile exists.
- Only `singlespawn` calls the `onSpawn` of the monster.
- With only `minamount` or only `maxamount`, the other one is 0. So `minamount="5"` alone creates between 0 and 5 monsters, and
  `amount` is not used.
- A raid without `repeat` leaves the list when the periodic check chooses it, and then `Game.startRaid` does not find it. A raid
  that starts by name stays in the list, so it can run again. A reload brings all of them back.
- `Game.startRaid` also returns `RETURNVALUE_NOERROR` when the raid has no steps and ends at once.
- `repeat` is false only when it is empty or begins with `f`, `n` or `0`. So `off` means yes.
- A number that is not right, such as `x="100a"`, becomes 0. The floor keeps only 8 bits.
- When the time between two steps is 2^31 milliseconds or more (about 25 days), the second one waits only one second.

## Marks on the map

The client shows a mark where a raid created monsters. A `singlespawn` marks the place of its monster. All the monsters of an
`areaspawn` share the place of the first one. A script does it with `monster:setRaidMapMarker([position])`.

A mark does not follow the monster. It goes away when the last monster that shares it leaves the game, so a reload does not take
it away. Who enters the game receives all the marks. At most 4096 monsters can have one. The clients that show the marks are in
[Character bazaar and Cyclopedia](character-bazaar-cyclopedia.md#raid-markers).

## How the code is organized

The code is in `src/game/raids/`:

| File | Contents |
| --- | --- |
| `raid.hpp` | `Raid` and `RaidStep`: what the files say, as plain values. What a step does is a `std::variant` with one type for each kind. |
| `raid_reader.*` | `readRaids`: from the files to those values |
| `raid_step.*` | `performRaidStep`: does one step and tells if the raid can go on |
| `raid_markers.*` | `RaidMarkers`: which monster holds which mark |
| `raids.*` | `Raids`: owns the loaded raids, the periodic check and the only raid that is running |

- A raid does not change after it is read. What changes while it runs is in one small value of `Raids`: the raid, the step, the
  scheduled call and the number of the run.
- The reader does not know that raids run, and the steps do not know which raid they belong to.
- The marks do not depend on the rest, because Lua raids use them too, also when the XML raids are disabled.

### Why it is organized this way

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| A step is a `std::variant` of plain values | The kinds are few and known. The build fails when a kind is not handled, and a test can look at what was read without running it. | Every step uses the memory of the largest kind. | If other modules had to add kinds without changing these files, a base class with virtual functions would be better. |
| The reader is apart from the action | All the rules of the files are in one place, with one function for a required attribute and its log. | A new kind changes two files. | With one or two simple kinds, reading and doing in the same place is shorter. |
| Tables for the elements, the types of text and the coordinates | Adding a name is one line. | A name that needs a rule of its own still needs code. | With two names, an `if` is enough. |
| Only one value for the raid that runs | Two raids at a time are not possible, and to stop the raid is to clear the value. | It does not allow raids in parallel. | If raids must run in parallel, this value becomes a list. |
| Scheduled calls keep only the number of the run | A call that is late finds another number, or no raid, and does nothing. | Each call looks for the raids of the game again. | If the call and its raid always ended together, a weak pointer would do the same. |
| A map only to count the marks of a position | The login sends each position once and in order, without visiting the monsters. | The position is also kept for each monster. | With very few marks, counting them each time would be simpler. |

### Calls that come back

A monster that appears and a script can run any Lua code. This code can load the raids again or start another one in the middle
of a step. For this reason:

- each run has a number that is never used again. After a step, `Raids` continues only if the same run is still there;
- the raid is held by a `std::shared_ptr` while its step is done, because a reload empties the list;
- the raids that a load reads go to the list only when all of them are ready. So the code outside `onRaid`, which runs while the
  file is read, does not find the raids of that load. When this code loads the raids again, only the
  result of its load stays, also when it fails.

The game asks to remove the mark of every creature that leaves it. When there are no marks, the answer is one comparison.

## Adding a kind of step

1. Add a struct with its values to `raid.hpp`, and add it to `RaidAction`.
2. Write the function that reads it in `raid_reader.cpp`, and add its row to `stepElements`. `findRequired` gives a required
   attribute and logs when it is missing, and `readPlace` reads a position. Return nothing to leave the step out.
3. Add its overload to `StepPerformer` in `raid_step.cpp`. Return false only when the raid must end. The build fails until this
   exists.
4. Add tests in `tests/unit/game/raids/`: one that reads it, with each attribute missing, and one that does it.
5. Add it to the tables of this guide.
