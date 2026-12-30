# Health change events

`onHealthChange` runs before a creature loses or gains health. It can read the
change, replace it or block it.

```lua
local halfDamage = CreatureEvent("HalfDamage")

function halfDamage.onHealthChange(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType, origin)
	if primaryType == COMBAT_HEALING then
		return primaryDamage, primaryType, secondaryDamage, secondaryType
	end
	return primaryDamage / 2, primaryType, secondaryDamage / 2, secondaryType
end

halfDamage:register()
```

## Rules

- `primaryDamage` and `secondaryDamage` are never negative, for damage and for
  healing. The type tells them apart: `COMBAT_HEALING` is healing, and all other
  types are damage. `primaryType` decides the direction of both parts.
- `attacker` is `nil` when no creature is behind the change, for example with
  some fields and conditions.
- Always return the four values. To block the change, return
  `0, primaryType, 0, secondaryType`.
- When a creature has more than one event, each event receives what the previous
  one returned.
- `creature:addHealth(value)` does not run `onHealthChange`, so a script can use
  it inside the event. There a negative value is damage.

A return that is not four numbers, or that has a negative amount, writes one
warning per event in the console, with the name of the event and its file. The
warning can appear again after a reload of the scripts. What is not a number
counts as zero, so `return true` and `return false` still block the change. The
sign of an amount is ignored.

`onManaChange` is different: its amounts keep the sign, because there the sign
tells a gain from a loss. Mana that a drain takes is negative, mana that the
creature gains is positive, and damage that the mana shield absorbs is positive.

## Update your own scripts

Before, damage arrived as a negative number. Change the scripts that expect it:

| Before | Now |
| --- | --- |
| `if primaryDamage < 0 then` | `if primaryType ~= COMBAT_HEALING then` |
| `creature:getHealth() + primaryDamage` | `creature:getHealth() - primaryDamage` |
| `creature:addHealth(-primaryDamage)` to heal | `creature:addHealth(primaryDamage)` |
| `attacker:addHealth(primaryDamage)` to reflect | `attacker:addHealth(-primaryDamage)` |
| `primaryDamage - 100` to hit harder | `primaryDamage + 100` |
| `return true` or `return false` | `return 0, primaryType, 0, secondaryType` |

Scripts that only multiply the amounts, return them as they are, or use
`math.abs` need no change.
