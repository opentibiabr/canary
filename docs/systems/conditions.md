# Conditions

A condition is a temporary or permanent state of a creature: poison, haste, a spell cooldown, a skill bonus, an outfit.
This document describes what each condition does. Scripts, saved characters and players depend on these rules, so a
change in the code must keep them or update this document.

Numbers written as `(27)` are identifiers saved in the database or used by scripts. They never change.

## Identity

Three values identify a condition on a creature:

| Value | Meaning |
| --- | --- |
| Type | What the condition is, for example poison or haste. |
| Source id | Where it comes from: `-1` default, `0` combat, or the number of the equipment slot, from `1` to `10`. A script can use another number from `-128` to `127`, and it is a different source. |
| Sub id | A number chosen by the script to keep apart conditions of the same type. The default is `0`. |

A creature holds at most one condition for each combination of the three. Adding another one with the same combination
refreshes the existing one, and the new one is discarded. Conditions with a different source or sub id live side by side.

Effects that are amounts, such as speed, bonuses, damage and regeneration, add up. The outfit, the light and the capacity of
the mana shield are one value of the creature: the last one applied replaces the others, and the end of any of them returns
the creature to its normal state, even while another one is active.

## Life of a condition

### Duration

The duration is in milliseconds. `-1` means permanent.

A condition has two clocks. The **remaining time** is what is saved and shown. The **end time** is an absolute moment, and
it decides when the condition expires.

- Setting a duration sets both. The end time of a permanent condition is the largest possible value.
- Changing the duration with the `TICKS` parameter changes only the remaining time. The end time is set when the
  condition starts.
- A condition created as permanent already has the largest end time before it starts.
- Starting with duration `0`, or a negative value other than `-1`, does not change the end time. In a new condition it is
  `0`, so it expires in the next execution.

### Adding

1. A null condition is refused. A type that the creature suppresses is refused too.
2. If the same combination exists, the existing condition is refreshed, and the result is success even when the refresh
   changes nothing.
3. Otherwise the condition starts. If it refuses to start, it is not added.
4. After haste is added, if the creature has an active paralysis with sub id `0` that is not suppressed, every paralysis is
   removed at once, with any source and sub id. Paralysis does the same to haste. A refresh does not do this. This applies
   to players and NPCs. On a monster both stay active and their amounts are added.

A mounted player dismounts when a new outfit condition is added. When one ends, a player who was dismounted this way tries
to mount again. This fails while another outfit condition is active.

The icons are sent to the player when a condition is added and when one ends. A refresh does not send them. Icons of
suppressed types are not shown.

### Added by combat

When combat adds a condition with success, also by a refresh that changes nothing, the player receives a message: `You are
poisoned.`, and in the same way `drowning`, `paralyzed`, `drunk`, `hexed` (the three hexes), `rooted`, `feared`, `cursed`,
`freezing`, `dazzled` or `bleeding`. Fire and energy have no message.

The time is recorded for poison, fire, energy, bleeding, paralysis, drown, freezing and cursed.

### Cleansing

A cleanse can remove poison, fire, energy, freezing, cursed, dazzled, bleeding, paralysis, rooted, fear and the
hex. No other type is offered to it, and a suppressed condition is not offered either. The cleanse charm chooses one of the
offered ones at random, removes it and protects the player from that type for 11 seconds. The three levels of the hex count
as one: they have one chance in the draw, and all of them are removed and protected together. The summon of a player does not
activate the charm.

### Suppression

A player suppresses a type while an equipped item suppresses it, and also during the first `minDelayBetweenConditions`
milliseconds (default `0`) after the time of that type was recorded. While a type is suppressed, the player does not count
as having the condition, and its damage does nothing.

### Common refresh rule

Most conditions follow this rule. The new condition is ignored when:

- its type is different;
- the existing one is permanent and the new one has a positive duration;
- the new duration is zero or more and the existing one ends later than the new one would.

Otherwise the existing condition takes the new duration and the values listed for its type. The sounds, the buff mark, the
owner and the persistent mark of the existing condition do not change, unless its section says so.

### Execution

A creature executes its conditions in the order they were added, normally once per second. The elapsed time is passed to
each one.

1. The effect of the type runs.
2. A permanent condition stops here and continues.
3. The remaining time decreases, down to `0`.
4. If the end time is in the past, the condition is removed and its effect is undone.
5. Otherwise the tick sound plays, if there is one.

### Ending

The condition leaves the creature first, and then its effect is undone. Code that runs while the effect is undone does not
find the condition anymore.

Removing a paralysis by type and source waits until the creature can take the next step, unless the removal is forced.

### Having a condition

A creature has a condition when it is not suppressed, the type and the sub id match, and the end time has not passed or the
condition is permanent. The source does not matter.

## What is saved

A condition is saved when it has the persistent mark. Without the mark it is saved only when it is not permanent and its
source is default or combat. Only the condition of Bakragore receives the mark, when the script asks for it.

On a normal death a condition is removed only when it would be saved and all of these are true: it does not have the
persistent mark, it is not permanent, and it is not a spell cooldown, a spell group cooldown, a mute or a taint of
Goshnar. When the player dies without skill loss, every condition that would be saved is removed, with no exceptions.

A saved condition is added when the player enters the game and runs its start effect again. After that:

- regeneration with the default source and sub id `0` takes the values of the vocation;
- the time offline, at most 21 days, is subtracted from muted, channel muted and yell. Those that reach `0` are removed.

## Types

"Icon" is the status icon shown to the player. Every condition marked as a buff also shows the party buff icon.

### Plain states

These do nothing by themselves. Other systems ask whether the creature has them, and the player code reacts when the fight
ends. They follow the common refresh rule.

An accepted refresh of a plain state, serene or invisible plays the add sound of the existing condition. The first add
plays no sound. Other types never play the add sound.

| Type | Icon |
| --- | --- |
| In fight (11) | Swords |
| Drunk (12) | Drunk |
| Rooted (29) | Rooted |
| Powerless (36) | Powerless |
| Taint of Goshnar (35) | Taint 1 to 5, given by the sub id. Another sub id shows no icon. |
| Bakragore (34), pacified (26), muted (17), channel muted (18), yell (19), exhaust (13, 24, 25) | None |

### Serene (38)

The state of the Monk vocation. The client is told when it starts and when it ends, but not
when it is refreshed. No icon.

### Cooldowns

Spell cooldown (27) and spell group cooldown (28). The sub id is the spell or the group. The client receives the sub id and
the remaining time when the cooldown starts and when a refresh is accepted, but only if the sub id is not `0` and the
duration is positive. No icon.

### Attributes (20) and hexes (31, 32, 33), mentor other (39)

They change values of the creature while they last. The hexes and mentor other show their own icon. Attributes shows none.

**Fixed values** are added on start and subtracted on end:

- skills and stats, only for players;
- charm chance, for any creature.

**Percent values** are converted to a fixed amount when the effect is applied, and that same amount is subtracted on end.
A value of `0` means "not set". If a skill or a stat has both a fixed and a percent value, only the percent value is used.

| Group | Amount |
| --- | --- |
| Skills | base skill × (value − 100) / 100 |
| Maximum health, maximum mana | current maximum × (value − 100) / 100 |
| Magic level | base magic level × (value − 100) / 100 |
| Capacity | capacity × value / 100 |
| Buffs | current buff × (value − 100) / 100 |
| Absorb, for each damage type | (100 − current absorb) × value / 100, rounded to the nearest |
| Increase, for each damage type | (100 − current increase) × value / 100, rounded to the nearest |

The results must match 32-bit floating point: first `(value − 100) / 100`, or `value / 100`, then the product with the base,
and then the decimals are dropped. For example, a base of 50 with value 206 gives 52. For absorb and increase, the integers
are multiplied first, the product is divided by 100, and the result is rounded to the nearest, with halves away from zero.

The values are applied in this order: buffs, absorbs, increases, charm chance, skills, stats.

**Defense** can be disabled. The creature then does not use its defense to block. It must stay disabled while at least one
active condition disables it.

**Refresh** follows the common rule. The old effect is undone, every value is replaced, and the new effect is applied.

**Drain body stage** is a value from `0` to `255`. It is given to the creature when a refresh happens, accepted or not, and
the stage of the existing condition is above `0`. A refresh does not change the stage of the existing condition.

**Shield attack reduction** is a value from `0` to `50`, used by the combat code. The combat code can tell whether the value
was set again or the condition was renewed after an attack used it. If so, that attack does not remove it.

When the effect is applied, a change in skills sends the skills to the player, and a change in stats sends the stats and
then the skills. When it is undone, a change in any of them sends both, once.

The icon of a monster is updated when a buff changes.
It is also updated when the last condition with the sub id of Exposed Weakness or Sapped Strength ends.

### Damage

Poison (1), fire (2), energy (3), bleeding (4), drown (16), freezing (21), dazzled (22) and cursed (23). Each one has its
own icon. The damage type follows the condition type.

A negative value is damage and a positive value restores health. There are two kinds.

**List of hits.** Each hit has a value and an interval, and hits happen in order. The duration is the sum of the
intervals. An added hit adds its interval to the duration already set, except to a permanent duration, which does not
change. The list comes from one of these:

- the script adds hits, with a number of rounds, an interval and a value. The interval is at least 1000;
- when the condition starts with an empty list, it is generated from the minimum, maximum and start values.

**Periodic.** The same value again and again, at each interval. Adding hits with `-1` rounds sets the value and the
interval, and makes the duration permanent. The periodic value parameter sets only the value, so the script must also set
the duration, and the interval if the default of 2000 is not wanted. The interval parameter has no minimum here: there is at
most one hit for each execution, so `0` hits in all of them. While the periodic value is not `0` the list is ignored. Adding
hits is refused only when it is above `0`.

Generating the list:

1. The total is a random number from the minimum to the maximum. If it is `0`, the condition refuses to start.
2. The first hit is the start value, limited to the maximum. If it was not set, it is the total divided by 20, rounded up,
   and at least 1.
3. The value of the hits goes down one by one, from the first hit to `1`. For the step number `k`, counted from 1, the goal
   is `k × total / first hit`, rounded down. Hits of the current value are added until one more would not bring the sum
   closer to the goal. Each value is used at least once. The hits are stored as negative values.

For a total of 20 and a first hit of 5, the hits are 5, 4, 3, 2, 2, 1, 1, 1, 1. For a total of 50 they are
5, 5, 4, 4, 3 (4 times), 2 (5 times) and 1 (10 times).

When one more hit is exactly as far from the goal as no hit, the rounding of 32-bit floating point numbers decides. The code
keeps this rule because the number of hits depends on it.

The interval of the generated hits is the interval parameter, and at least 1000. The duration becomes the sum of them, even
when it was permanent.

**Delayed.** Without this mark, the first hit happens when the condition starts, and it leaves the list. If that hit fails,
the condition is not added. The duration still includes the interval of that hit, so the condition lasts one interval more
than the last hit. A periodic condition also hits at the start. With the mark, the first hit waits for its interval.

**Permanent list.** With a permanent duration the first hit does not leave the list, and it repeats at its interval. While
the creature is on a field of another damage type, the list advances.

**Standing on a field.** While the creature is on a field of the same damage type, the list does not advance: the first
hit repeats at its interval, and neither the remaining time nor the time until the end decreases. This does not apply to
periodic damage.

**A hit:**

1. If the creature suppresses the type, nothing happens and the hit counts as done.
2. The owner is the attacker. It is searched first as a player and then as any creature. It may not exist anymore.
3. If the attacker is a player and the condition comes from a spell or a rune, the damage gets the party bonus of the
   sorcerer.
4. If the condition comes from a field and both are players, the damage is halved and rounded to the nearest, with
   halves away from zero.
5. If the attack is not allowed, a puff is shown, except for hidden creatures and NPCs, and the hit fails.
6. The hit can be blocked, but shield defense and armor are not used. The mantra protection of the target applies only to a
   hit at the start or at a refresh. A blocked hit fails, with no puff and no tick sound.
7. The tick sound plays and the health changes.

**Refresh** does not use the common rule. The new condition replaces the current one when:

- it has the force update mark; or
- the total damage of the new one is higher, except when the current one is permanent and the new one has a positive
  duration.

The total damage is the sum of the hits that remain, or the average of the minimum and the maximum, rounded down, when
there is no list. Only its size matters, not the sign. The periodic value does not count, so a periodic condition without a
list, a minimum and a maximum has a total of `0`.

A replacement takes the duration, the owner, the minimum, maximum, start, interval and periodic values, the list, and
whether it came from a spell or a rune. The marks "field", "delayed" and "force update" of the existing condition stay, so
its own "delayed" mark decides whether a hit happens at once.

The first hit keeps the time that was left for the next hit of the old one. If the old one has no hits left, the first hit
waits for the interval parameter of the new condition, even if that hit was added with another interval. If the new list
must be generated and its total is `0`, the condition stays with no hits and duration `0`.

### Speed: haste (5) and paralysis (6)

The condition changes the speed by a fixed amount, which is undone on end. Each one has its own icon.

The amount comes from the speed parameter. Setting it also chooses the type: a positive value makes the condition haste, and
`0` or a negative value makes it paralysis. Without the parameter, the type is the one given at the creation. A condition
that is active on a creature cannot change its type: a value that asks for the other type is ignored, and the amount stays the
same. The script still receives `true`.

An amount of `0` means that it was not chosen, and it comes from the formula when the condition starts:

- `reference = base speed − 40`;
- `minimum = mina × reference + minb` and `maximum = maxa × reference + maxb`, both rounded toward zero;
- `amount = random number from minimum to maximum − base speed`.

A paralysis from the formula never leaves the base speed below 40. A creature whose base speed is already lower goes up to 40.

**Refresh:** any new duration is accepted, even a shorter one, except that only another permanent one changes a permanent condition. The
difference between the new and the old amount is applied.

**Healing.** A healing spell removes every paralysis of the creatures that it heals, at once. This applies to the spells of
players and to the `combat` spell of monsters with the type `COMBAT_HEALING` and without an area. With an area it would
also free the players near the monster. A script spell does it with `COMBAT_PARAM_DISPEL`, for every creature that the
spell reaches. A heal that is refused, regeneration, life leech and `Creature:addHealth` do not remove it.

**Paralysis deflection.** This happens when a player who wears boots with this imbuement receives a new paralysis with the
same source and sub id as the current one. With several imbuements, the highest chance counts, and one that deflects is
enough.

1. If the imbuement deflects in player fights and the attacker is a player without the same protection, the paralysis is
   also given to the attacker, without an owner.
2. A number from 1 to 100 is drawn. When it is not above the chance, every paralysis is removed at once and the player
   receives the event message `You are unparalyzed by vibrancy.` The chance is set in the imbuement. If it is `0`, it is 15,
   25 or 50 for the levels 1, 2 and 3.

The new paralysis is ignored when the current one was removed. It is also ignored when the imbuement deflects in player
fights and the attacker is a player, even if the attacker has the same protection and received nothing.

### Fear (30)

The player runs away from the position of the caster. Its own icon is shown. Another creature can have the state, but it
does not move.

The direction is chosen when it starts, by the side where the caster is:

| Caster | First direction |
| --- | --- |
| West or southwest | East when in the same row, otherwise north |
| North or northwest | South when in the same column, otherwise east |
| East or northeast | West when in the same row, otherwise south |
| South or southeast | North when in the same column, otherwise west |
| Same tile | A random free direction. If there is none, it is chosen again later. |

At each execution, when the creature has fewer than two steps to walk, a new path is searched:

1. For the current direction, a point is placed 15 tiles from the creature, on the side opposite to the direction.
2. The creature takes a path to the reachable tile farthest from that point. The tile is at most 30 tiles from the point on
   each axis and has a clear line of sight to it.
3. If there is no path, the point is placed at 9, 3 and then 1 tiles.
4. If the creature is already on the best tile for the last of these points, it stays there, and the next execution uses the next
   direction.
5. If all fail, the next of the eight directions, clockwise, is tried. An execution tries each direction once. The direction
   reached is kept for the next execution.

When no neighbor tile is free the search stops until the next execution. A tile is free when the creature can enter it, no
visible creature is there, and it has no field that deals damage.

The walk starts right after the execution, only if the player still has fear.

When the walk starts, the current walk stops, the target and the follow are cancelled, and the login protection and the
idle time are reset. When a feared player finishes a walk, the search runs again at once with no elapsed time. That does
not end the condition, even if its time has passed.

When fear ends the creature stops walking, and combat cannot fear the player again for 10 seconds. A condition
added directly by a script ignores this limit. A fear that was loaded has lost the position of the caster, which becomes
the position 0, 0, 0.

Refresh follows the common rule. The position of the caster and the direction do not change.

### Regeneration (14)

Restores health and mana, each with its own amount and interval. The default interval is 1000 for both and the default
amount is `0`. No icon.

- The time since the last gain is counted for each one. When it reaches the interval, the gain happens and the count
  returns to `0`.
- For a buff on a player, the interval is divided by the spell cooldown rate of the server.
- In a protection zone nothing is gained, but the time is still counted. The daily reward streak of a player, stored as
  `streak` in `daily-reward`, changes this. Health is gained there from streak 2 and doubled from 5. Mana is gained from
  streak 3 and doubled from 6.
- When a buff really increases the health of a player, the player sees `You were healed for N hitpoints.` and the players
  nearby see `<name> was healed for N hitpoints.` It is `hitpoint` when N is 1. N is the real gain.
- The stats are sent to the player when it starts, when it ends and at every refresh, accepted or not.
- A negative amount is a loss.

Refresh follows the common rule and takes the amounts and the intervals. The counts continue.

### Soul (15)

Gives soul points to a player at an interval, outside protection zones. In a protection zone the time is still counted. The
default amount and interval are `0`, and an interval of `0` gives soul at every execution.
Refresh follows the common rule and takes the amount and the interval. No icon.

### Mana shield (10)

Damage is taken from the mana. The condition may have a capacity. With a capacity, the creature receives it as the current
and the maximum value of the shield, and shows the new mana shield icon. With `0`, the shield has no limit and shows the
old icon. On end both values return to `0`. The stats are sent at each change.

Refresh always replaces the current one, with any duration, even a permanent one. Both values go to `0` first and then to
the new capacity, and the stats are sent both times.

The saved capacity is the original one, not what is left, so the shield is full again after login.

### Light (9)

Gives light to the creature, with a level and a color. A script value keeps only its
lowest 8 bits, and then a level of `0` becomes 1. The default for a
script is level `0` and color `0`.

- The light loses one level at a regular interval, so that it ends with the condition. The interval is the duration
  divided by the level, and a level of `0` counts as 1. An execution removes one level at most, and then the time is counted
  again from `0`.
- Each step lowers the light of the creature by one. The light of an item of a player does not change it, even when it is
  stronger and is the one shown.
- A permanent light does not lose levels.
- The saved level is the original one, so after login the light starts again at full level.
- On end the creature returns to its normal light.

Refresh follows the common rule, takes the level and the color, and starts the interval again. No icon.

### Invisible (8)

The creature disappears when it starts. It appears again on end, unless another condition keeps it invisible. Refresh
follows the common rule. No icon.

### Outfit (7)

Changes the look of the creature. The look is given directly, or by the name of a monster. The name is resolved when it is
needed, because the monster may be loaded later. On end the creature returns to its default outfit. No icon.

The condition refuses to start when the monster does not exist. When the option `warnUnsafeScripts` is on, it also refuses
a look that is not registered, because it can crash the client. An empty look, with type `0`, is always accepted.

**Refresh** checks the new look first. An unknown monster or a look that is not registered changes nothing, not even the
duration. Then the common rule decides:

- a new monster name, different from the current one, changes the look to that monster;
- a look given directly replaces the current look;
- an empty look, or the same monster name, only renews the duration.

If the new condition has both a look and a monster name, the look wins at the start and a new monster name wins at a
refresh. A look given directly also replaces the remembered name, so the previous name then counts as new. An unknown name
is refused at a refresh only when it differs from the current one. The check for looks that are not registered ignores item
looks. Every accepted refresh sends the look again.

## Parameters used by scripts

A script sets a parameter by its number. A parameter that a type does not use is ignored. The script always receives `true`.

**All types:** owner (1), duration (2), buff mark (44), sub id (45), tick sound (58), add sound (59), drain body stage (61),
limited to `0` to `255`.

| Type | Parameters |
| --- | --- |
| Regeneration | health gain (4), health interval (5), mana gain (6), mana interval (7) |
| Soul | gain (12), interval (13) |
| Speed | speed (9) |
| Light | level (10), color (11) |
| Mana shield | capacity (55) |
| Fear | position of the caster (60), only from the server code |
| Damage | delayed (8), minimum (14), maximum (15), start (16), interval (17), force update (18), periodic value (35), field (46). The minimum, maximum, start and interval ignore the sign. |
| Attributes, fixed | melee (19), fist (20), club (21), sword (22), axe (23), distance (24), shield (25), fishing (26), maximum health (27), maximum mana (28), magic level (30), critical chance (47), critical damage (48), life leech chance (49), life leech amount (50), mana leech chance (51), mana leech amount (52), charm chance (82) |
| Attributes, percent | maximum health (31), maximum mana (32), magic level (34), capacity (54), melee (36), fist (37), club (38), sword (39), axe (40), distance (41), shield (42), fishing (43), damage dealt (56), damage received (57), healing received (83), healing dealt (84), harmony bonus (85), auto attack damage dealt (86) |
| Attributes, absorb | physical (62), fire (63), energy (64), ice (65), earth (66), death (67), holy (68), life drain (69), mana drain (70), drown (71) |
| Attributes, increase | the same order, from physical (72) to drown (81) |
| Attributes, other | disable defense (53) |

"Melee" sets club, sword and axe together. Negative values of the percent stats and percent buffs count as `0`.

The damage dealt buff of the attacker and the damage received buff of the target count once for each hit and change both
parts of the damage, before the defenses of the target. The flat bonuses added later are not changed. A hit has the same
result with or without an `onHealthChange` event, and the event receives the amounts with the buffs already applied.
`creature:addHealth` ignores both buffs.

A script creates a condition with the type, the source (default `0`, combat), the sub id (default `0`) and the persistent
mark (default false). The duration starts at `0`. A type that cannot be created gives `nil`. Agony (37) is reserved and
cannot be created. Type `0` is a mistake of the script: the server reports an error, and the result is the last argument of
the call, not a condition. In parameters, true counts as 1 and false as 0.

Besides the parameters, a script can clone a condition, read its id, sub id, type, icons, end time and duration, set the
duration, add damage hits, set the speed formula and set the outfit. The formula receives mina, minb, maxa and maxb. Hits are
added with rounds, interval and value, and the result is false when they are refused. The last three functions return `nil`
on other types. The icons are returned as a list of names, such as `Burn` or `PartyBuff`.

## Saved format

The conditions of a player are one sequence of bytes. The numbers are little endian. Each condition is a list of
attributes and ends with the byte `254`. An attribute is one byte with its identifier followed by its value.

Every condition begins with this list, in this order. The first five must come first and in this order to be read:

| Id | Value | Type |
| --- | --- | --- |
| 1 | Type | int8 |
| 2 | Source id | int32 |
| 3 | Remaining time | int32 |
| 27 | Buff mark | uint8 |
| 28 | Sub id | uint32 |
| 31 | Tick sound | uint16 |
| 30 | Add sound | uint16 |
| 35 | Persistent mark | uint8 |

Then the values of the type, written in this order:

| Type | Attributes |
| --- | --- |
| Damage | delayed 8 (uint8), periodic value 26 (int32), owner 9 (uint32, only when not `0`), source spell 36 (uint8, only when known), and one attribute 10 for each hit: time left, value, interval (three int32) |
| Speed | amount 11 (int32), mina 12, minb 13, maxa 14, maxb 15 (float), owner 9 (uint32, only when not `0`) |
| Light | color 16, level 17, time since the last change 18, interval 19 (uint32) |
| Regeneration | health interval 4, health gain 5, mana interval 6, mana gain 7 (uint32) |
| Soul | gain 21, interval 20 (uint32) |
| Mana shield | capacity 29 (uint32) |
| Outfit | the look 25, 26 bytes, described below |
| Attributes | one attribute 22 (int32) for each skill, one 23 (int32) for each stat, one 24 (int32) for each buff, absorbs 32, increases 33, charm chance 34 (int8), shield attack reduction 37 (uint8, only when not `0`) |

All the values of attributes are written, also `0`, in this order:

- Skills, 13: fist, club, sword, axe, distance, shield, fishing, critical chance, critical damage, life leech chance, life
  leech amount, mana leech chance, mana leech amount.
- Stats, 5: maximum health, maximum mana, soul (not used, always `0`), magic level, capacity.
- Buffs, 7: auto attack damage dealt, damage dealt, damage received, healing received, healing dealt, harmony bonus, mantra
  (no parameter sets it).
- Damage indexes, 14: 0 physical, 1 fire, 2 earth, 3 energy, 4 undefined, 5 life drain, 6 mana drain, 7 healing, 8 drown,
  9 ice, 10 holy, 11 death, 12 agony, 13 neutral.

Attributes 32 and 33 have one identifier followed by 14 pairs: the index (uint8) and the value (int32). Exactly 14 pairs are
read.

The look has: look type, item look and mount (uint16 each); head, body, legs, feet, addons, mount head, mount body, mount
legs and mount feet (uint8 each); one unused byte, ignored when reading; familiar, wing, aura, effect and shader (uint16
each).

The percent values of attributes, the marks "disable defense" and "force update", the drain body stage, the monster name of
an outfit and the caster of a fear are not saved. The amounts that were already calculated are. These are not saved either:

- the minimum, maximum, start, interval and field mark of damage. A loaded damage from a field is no longer halved between
  players, and a loaded periodic damage has duration `0`: it can hit once at the start and ends in the next execution;
- the counts of regeneration and soul;
- the owner of any type other than damage and speed.

When reading:

- the first five attributes choose the type. If they are wrong, or the type is not known, the reading of the whole list
  stops;
- after them, attributes may come in any order;
- an attribute that the type does not know, or a value that is cut, discards the condition. The reading continues from that
  point, so the next conditions are usually lost too;
- the list may end without the byte `254`;
- the duration of a damage condition is the sum of the intervals of its hits. The saved remaining time is not used;
- values over the expected number of skills, stats or buffs, and unknown damage indexes, are skipped and logged;
- a shield attack reduction above `50`, or an unknown source spell, discards the condition.

## How the code is organized

The code is in `src/creatures/conditions/`:

| File | Contents |
| --- | --- |
| `condition.*` | `Condition`: identity, duration, marks, sounds, owner and the common steps of every type |
| `condition_set.*` | `ConditionSet`: the conditions of one creature |
| `condition_rules.hpp` | The table with one row for each type |
| `condition_effects.hpp` | The list of effects and the steps that an effect can have |
| `effects/` | What each effect does |
| `effect_context.*` | What an effect can see and ask |
| `condition_archive.hpp` | Reads and writes the saved format |
| `condition_damage.hpp` | Which condition leaves each kind of damage |
| `condition_protection.*` | `ConditionProtection`: which conditions a player cannot receive now, and until when |
| `player_conditions.*` | `PlayerConditions`: messages, icons, end of a fight, mount, mute, yell, vocation, cooldowns, items, stairs, sleep, time offline and the cleanse charm of a player |
| `monster_conditions.*` | The conditions that the spells of the monsters give |

- `Condition` is one final class for all types. What a type does is in its effect, a plain value inside a `std::variant`.
  There are no virtual functions, and a copy of the condition copies the effect.
- What is only data is in the table of rules: effect, icon, refresh rule, death, cleanse, sounds, the word of the messages, the
  delay between two attacks, the protection zone, the time offline and the opposite type. The build fails when a type has no row, or when a message has no word.
- `Creature` and `Player` only say what happened. What it changes in the player is in `PlayerConditions`.
- `Condition::create` receives the type and a `ConditionOptions`, with each value by its name.
- The headers of this folder only declare `Creature`, `Player`, `Monster` and `MonsterSpell`, and do not include them.
- An effect declares its saved values once, in the function `saved`. The same declaration reads and writes them.
- An effect remembers what it gave to the creature and takes back exactly that.

### Why it is organized this way

Before, each kind of condition was a class derived from `Condition`, such as `ConditionDamage` and `ConditionSpeed`, with
`virtual` functions. That works, but it did not fit conditions well:

| Before | Problem | Now |
| --- | --- | --- |
| One derived class for each kind, with `virtual` functions | Conditions run all the time, and each step was a call that the compiler usually cannot put inline. To follow one step, a person had to read the base class and every class that changes it. | One `Condition` with an effect stored by value. The common steps are in one place. |
| `switch` and `if` lists of types in several files | A new type that is missing in one list still compiles, and fails only in the game. | One table. The build fails when a type has no row. |
| `Creature` owned the list, and each caller handled its changes | A hit or a script can change the list while it is being read. | `ConditionSet` owns the list and its rules. |

Inheritance is the right tool when the code uses objects through the base class and new kinds come from outside, as with
`Creature`, `Player` and `Monster`. Here all the kinds are known when the server is built.

The effects do not share a base class with empty default functions either. Without `virtual`, a call through that base would
run the empty function without any error. Each effect declares only the steps it has, and `condition.cpp` decides what happens
without one. A step with the wrong parameters does not compile.

The change also made the common operations faster. Median times in a small program with a simulated server, on one PC
(December 2026):

| Operation | Before | After | Change |
| --- | --- | --- | --- |
| Run 30 cooldowns | 192.9 ns | 77.7 ns | 60% less |
| Run 3 cooldowns | 20.9 ns | 11.5 ns | 45% less |
| Look for a type that is not present, with 30 cooldowns active | 22.7 ns | 2.5 ns | 89% less |
| Copy a damage condition with 10 hits | 173.7 ns | 25.9 ns | 85% less |

They compare the whole change: the effect by value, the table and `ConditionSet`. How much comes from each one was not
measured. A few operations got slower, and the pull request lists them too. The effect on the CPU of a real server was not
measured. The complete list is in the [pull request](https://github.com/opentibiabr/canary/pull/4237).

This choice has costs:

- Every condition uses the memory of the largest effect.
- A new effect must be in the `std::variant`, so the files that include it are compiled again.
- Templates and concepts are harder to read than a `virtual` function. They stay in `condition.cpp` and
  `condition_effects.hpp`.

If effects must come one day from outside this folder, such as plugins, think again about `virtual` functions.

### Calls that come back

A call to the server can add or remove conditions of the same creature. For example, a hit can kill it. These rules keep that
safe:

- While the conditions run, one that leaves keeps an empty place until the end, so no other condition is skipped and none is
  released while its code runs. A condition added by another one goes to the end and
  runs in the same execution.
- A condition stops running before its effect is undone, so it ends only once.
- After a call that can come back, an effect asks `context.running()` before it does more.
- The iterators of `ConditionSet` are only for reading. A loop that adds or removes conditions uses `all()`, which returns a
  copy of the list.
- When a call removes the type of a condition that is still starting, that condition is undone and not added.
- When the start of a condition adds an equal one, the newer stays and the older is undone. If that takes away what the newer
  gave, as with an outfit, the effect gives it again in `restore`.
- The outfit event runs before the look changes. If a script of the event removes the outfit condition, its look does not
  stay: the creature gets the look of the newest outfit condition that is left, or its default look. This is another change of
  outfit, so a script of the event can refuse it, and then the look does not change.
- A condition that is on a creature cannot be added to another one. Use `clone`.

### Adding a new type

When the new type uses an effect that exists, add its number before `CONDITION_COUNT` and one row in `condition_rules.hpp`.

For a new effect:

1. Write a struct in `effects/` that has only the steps it needs. Set `needsCreature` when its refresh does not work
   without a creature.
2. If it saves values, declare them in `saved`. Never change the number, the size or the order of values that exist.
3. Add it to the `std::variant` in `condition_effects.hpp` and use it in a row of the table.
4. Add its files to `src/creatures/CMakeLists.txt` and `vcproj/canary.vcxproj`.
5. Add its exact bytes to `samples()` in `tests/unit/creatures/conditions/condition_serialization_test.cpp`.
