# ext-example

A minimal extension. It is left out of a build by default, also with
`-DFEATURE_EXTENSIONS=ON`, because its talkaction is open to every player. To
compile it, add `-DEXTENSIONS_DISABLED=` (empty), as the preset
`linux-debug-extensions` does.

It counts the logins and the experience before bonuses since the server started,
through two typed event subscriptions (`playerOnLoginComplete`,
`playerOnGainExperience`), exposes the counters to Lua as `ExtExample.getStats()`
and ships the talkaction `!extexample`.

The experience counter is not what the players received: `playerOnGainExperience`
runs before the XP boost, stamina, low level, base rate, hazard and animus
mastery bonuses are applied.

| Piece | Where |
|---|---|
| Entry point `AddExtension_ext_example` | `src/ext_example.cpp` |
| `onStartup`: reads `greeting` from `extensions/ext-example/config.lua` | `src/ext_example.cpp` |
| Two event subscriptions | `src/ext_example.cpp` |
| `onLuaInit`: registers the `ExtExample` table | `src/ext_example.cpp` |
| `onShutdown`: logs the totals | `src/ext_example.cpp` |
| Talkaction `!extexample` | `data/scripts/talkactions/ext_example.lua` |

Configuration: copy `config.lua.dist` to `config.lua` in this folder (ignored by
git, like the server's own `config.lua`). Without it the default greeting is used.

Expected log lines:

```
[extensions] loaded: ext-example
[ext-example] started, greeting: "Hello from ext-example"
...
[ext-example] stopped: logins=1, experience=1234
```
