# Vocations

A vocation decides what a player gains with each level, how fast the player regenerates and attacks, how much each skill level and
magic level costs, and what multiplies the damage and the defense. This guide explains the file, what a reload does, how the code
is organized and how to extend it.

## The file

The vocations are in `XML/vocations.xml`, in the core folder (`coreDirectory` in `config.lua`, normally `data`). A short example:

```xml
<vocations>
	<vocation id="0" name="None" />
	<vocation id="4" clientid="1" baseid="4" fromvoc="4" name="Knight" description="a knight" gaincap="25" gainhp="15" manamultiplier="3.0">
		<formula meleeDamage="1.0" distDamage="1.0" defense="1.0" armor="1.0" />
		<mitigation multiplier="1.3" primaryShield="2.05" secondaryShield="1.25" />
		<pvp damageReceivedMultiplier="1.0" damageDealtMultiplier="1.0" />
		<skill id="2" multiplier="1.1" />
		<gem quality="0" name="lesser guardian gem" />
	</vocation>
</vocations>
```

Keep a vocation with id 0. Players without a vocation use it, and all players use its gains up to level 8.

### Attributes of a vocation

Only `id` is required. The case of these names matters, so `canCombat` needs its capital letter.

| Attribute | Default | Meaning |
| --- | --- | --- |
| `id` | | The number of the vocation in the server and in the database, up to 65535. |
| `name` | `none` | The name for scripts, items and commands. Upper or lower case does not matter there. |
| `description` | empty | The text when someone looks at the player, such as `a knight`. |
| `clientid` | 0 | The number of the vocation in the client, up to 255. |
| `baseid` | 0 | The id of the vocation before any promotion, up to 255. The Wheel of Destiny and the shared experience use it. |
| `fromvoc` | 0 | The id of the vocation that is promoted to this one. A vocation that is not a promotion has its own id here. |
| `avatarlooktype` | 0 | The look of the avatar form. |
| `magicshield` | no | Tells the client that the vocation has the magic shield. |
| `canCombat` | yes | With `no`, players of this vocation and players of vocation 0 cannot hurt each other. In vocation 0, `no` protects its players in every fight between players. It does nothing between two other vocations. |
| `gaincap` | 5 | Capacity for each level, in the unit that the player sees. |
| `gainhp` | 5 | Health for each level. |
| `gainmana` | 5 | Mana for each level. |
| `gainhpticks` | 6 | Time between two gains of health, in milliseconds. |
| `gainhpamount` | 1 | Health of each gain. |
| `gainmanaticks` | 6 | Time between two gains of mana, in milliseconds. |
| `gainmanaamount` | 1 | Mana of each gain. |
| `gainsoulticks` | 120000 | Time between two gains of soul, in milliseconds. |
| `soulmax` | 100 | The most soul points, up to 255. |
| `attackspeed` | 1500 | Time between two attacks, in milliseconds. |
| `basespeed` | 110 | The speed at level 1. |
| `manamultiplier` | 4.0 | How many times more mana a magic level costs than the one before it. |

The defaults of `gainhpticks` and `gainmanaticks` are very fast, so always write these two.

The rates of `config.lua` also change the regeneration and the attacks: `rateHealthRegen`, `rateManaRegen`, `rateHealthRegenSpeed`,
`rateManaRegenSpeed`, `rateSoulRegenSpeed` and `rateAttackSpeed`. An amount is multiplied by its rate, and a time is divided by it.

### Elements inside a vocation

All of them are optional, and the case of the element names does not matter. The case of their attributes does.

| Element | Attributes | Meaning |
| --- | --- | --- |
| `formula` | `meleeDamage`, `distDamage`, `defense`, `armor` | Multiply the damage and the defense. The default is 1.0. |
| `mitigation` | `multiplier`, `primaryShield`, `secondaryShield` | Change the mitigation, as explained below. The default is 1.0. |
| `pvp` | `damageReceivedMultiplier`, `damageDealtMultiplier` | Multiply the damage between players. The default is 1.0. |
| `skill` | `id`, `multiplier` | How many times more tries a level of the skill costs than the one before it. |
| `gem` | `quality`, `name` | The item that the Wheel of Destiny uses as a gem: 0 is lesser, 1 is regular and 2 is greater. |

In the mitigation, `multiplier` multiplies the shielding skill. `primaryShield` multiplies the defense of a shield or of a weapon
for one hand, and `secondaryShield` the defense of a weapon for two hands. With a bow, a crossbow, a spellbook or a quiver,
`secondaryShield` multiplies the whole result.

| Skill | `id` | Tries for level 11 | Default multiplier |
| --- | --- | --- | --- |
| Fist | 0 | 50 | 1.5 |
| Club, sword, axe | 1, 2, 3 | 50 | 2.0 |
| Distance | 4 | 30 | 2.0 |
| Shielding | 5 | 100 | 1.5 |
| Fishing | 6 | 20 | 1.1 |

The ids 7 to 12 are the critical hit and the leeches. They are accepted, but these skills are not trained, so they do nothing.

### Wrong values

| In the file | What happens |
| --- | --- |
| The file is missing or is not valid XML | An error in the log. The server does not start. In a reload, the vocations of before stay. |
| A vocation without `id` | A warning, and it is left out. |
| The same `id` twice | The second one changes only what it says. The rest stays as in the first one. |
| A `skill` without `id`, or with an id above 12 | A warning, and the skill is left out. |
| A `skill` without `multiplier` | An error in the log, and the multiplier is 0, not the default. |
| A `gem` with a quality from 3 to 255 | It is ignored. |
| A `gem` with a quality above 255, negative or without a number | It changes the gem of quality 0, with an error in the log. |
| A `baseid` that does not exist | A warning. The gems of the vocation can only have the general supreme modifiers. |
| A whole number with text or decimals, such as `5abc` or `1.5` | It is 0, without a log. |
| A whole number that is empty, negative, too large or not a number | It is 0, with an error in the log. |
| A number with decimals and text after it, such as `1.5abc` | The text is ignored. With a comma, `1,5` is 1. |
| `clientid`, `baseid` or `soulmax` from 256 to 65535 | It begins again at 0, so `soulmax="300"` is 44. |
| `magicshield` or `canCombat` | Yes when the first letter is `1`, `t` or `y`, in upper or lower case. Any other text, also an empty one, is no. |
| An attribute or an element with an unknown name | It is ignored, without a log. |

An `id` that is not a number is also 0. Then the vocation 0 or the fist skill is changed, so look at the errors in the log.

## The cost of a level

Skill level 11 costs the tries of the table above, and each level after it costs the multiplier times more. Magic level 1 costs
1600 mana, and it grows in the same way:

```text
tries of skill level L = tries of level 11 * multiplier ^ (L - 11)
mana of magic level M  = 1600 * manamultiplier ^ (M - 1)
```

The decimals of each result are cut. The multipliers have the precision of a `float`, and this can be seen: 50 tries with a
multiplier of 1.4 are 69 for level 12, not 70. The values are saved with the players, so do not change the precision.

A level that costs 0 cannot be reached, because the server reads it as "this is the maximum". This happens when:

- the cost does not fit in 64 bits. With a multiplier of 3.0 it is magic level 35;
- the multiplier is 0 or negative. Then only the first level can be reached;
- the multiplier is below 1.0 and the cost goes below 1.

After the first cost of 0, all the levels cost 0.

## Reload

`/reload vocations` reads the file again and then loads all the scripts again, because spells, weapons and items keep the ids of the
vocations that they name. When the file cannot be read, the vocations do not change and the command says that it failed, but the
scripts are still loaded.

A good reload creates new vocations. A player who is online keeps the old one until the next login, or until a script calls
`player:setVocation`. Until then:

- the gains, the costs, the factors and the attack speed of the player are the old ones;
- what the server asks by id is already new: the promotion of a vocation, the gains of vocation 0 up to level 8 and the highscores.

The regeneration of the food keeps its own copy of the amounts and times, with the rates of `config.lua` already in them. To eat more
only makes it last longer. The copy is made again in the login, when the vocation of the player changes, and when the player eats
after the food ended. So a new `rateHealthRegen` reaches each player in one of these moments, but a new `rateAttackSpeed` reaches
everyone at once.

## Surprising, but intended

- An unknown name is the vocation 0, not an error. `Vocation("sorcerrer")` in Lua gives the vocation None, and a wrong name in
  the list of a spell or an item gives it to players without a vocation.
- A vocation without `fromvoc` is a promotion of vocation 0. Write its own id to avoid this.
- When two vocations have the same name, or the same `fromvoc`, the one with the lowest id is found.
- Every element inside `<vocations>` is read as a vocation, whatever its name is. To turn one off, put it in a comment.
- `armor` loses its decimals before it is used: 1.5 works as 1, and 0.9 as 0. `distDamage` does the same in one of the two
  formulas of distance weapons.
- A rate of 0 or below in `config.lua` gives 0. For `rateAttackSpeed` this means no time between attacks, not "never".
- In Lua, a vocation from before a reload is not equal to the new one with the same id.

## How the code is organized

The code is in `src/creatures/players/vocations/`:

| File | Contents |
| --- | --- |
| `vocation_data.hpp` | `VocationData`: what the file says about one vocation, with the defaults. `VocationRegeneration`: the times and amounts of the regeneration. `VocationFactors`: the nine multipliers of damage, defense and mitigation. |
| `vocation_reader.*` | `readVocations`: from the XML document to those values |
| `level_costs.*` | `LevelCosts`: the cost of each step of a progression, and the total up to a step |
| `vocation.*` | `Vocation`: one vocation, with its costs and its supreme modifiers. `Vocations`: all of them, the load and the questions by id, name and promotion. |

- A vocation never changes after it is created. Nothing is calculated later and kept, so two equal questions have equal answers.
- The reader does not open files and does not know the registry. A test can read a text.
- The registry changes only at the end of a load, when all the new vocations are ready.
- `Vocation` does not know the registry. The supreme modifiers come from the name of the base vocation, so the registry finds
  them during the load. A vocation that is created without the registry has none.

### Why it is organized this way

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| Tables of names and members in the reader | A new attribute is one line, and all of them follow the same rules. | An attribute with a rule of its own needs code. | With very few attributes, reading them one by one is shorter. |
| All the costs are calculated during the load | The answer in a fight is one read, without a map and without a change of state. | Up to 24 KB for each progression, and some KB in the usual ones. | If there were thousands of vocations, calculating on demand would use less memory. |
| One class for the skills and for the magic level | Both have the same formula and the same limits. | The caller converts a level to a step. | If one of them gets another formula, it needs its own class. |
| New objects in a reload | A player in a fight never sees half of a change. | Players online keep the old values for some time. | If a change must reach everyone at once, the reload has to set the vocation of each player again. |

### Cost of the questions

| Question | Cost |
| --- | --- |
| `getId`, `canCombat`, `getFactors` and the other plain values | One read |
| `getReqSkillTries`, `getTotalSkillTries`, `getReqMana`, `getTotalMana` | A comparison and one read |
| `getAttackSpeed` and the regeneration | One read of the configuration and one division or multiplication |
| `getVocation` | A search in an ordered map |
| `getVocationId`, `getPromotedVocation` | Visits the vocations until it finds one |
| `getWheelGemId` | A search of the item by name |

`LevelCosts` keeps at most 1000 steps. Only multipliers from about 0.993 to 1.04 have more. After the last step of the table, the
cost is calculated at each question, and a total adds the steps that are missing. It always ends, but avoid these multipliers
together with levels above 1000.

## Adding an attribute

1. Add a member with its default to `VocationData`, to `VocationRegeneration`, or to `VocationFactors` when it is a multiplier.
2. Add its row to `vocationAttributes`, `regenerationAttributes` or `factorAttributes` in `vocation_reader.cpp`.
3. For a member of `VocationData` or `VocationRegeneration`, add a getter to `Vocation`. The factors already have `getFactors`.
4. Add it to the tests in `tests/unit/players/vocations/` and to the tables of this guide.
