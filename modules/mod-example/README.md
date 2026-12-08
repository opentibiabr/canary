# mod-example

A minimal native module, built only with `-DFEATURE_MODULES=ON`.

It counts the logins and the experience gained since the server started, through
two typed event subscriptions (`playerOnLoginComplete`, `playerOnGainExperience`),
exposes the counters to Lua as `ModExample.getStats()` and ships the talkaction
`!modexample`.

| Piece | Where |
|---|---|
| Entry point `AddModule_mod_example` | `src/mod_example.cpp` |
| `onStartup`: reads the optional `modExampleGreeting` key from `config.lua` | `src/mod_example.cpp` |
| Two event subscriptions | `src/mod_example.cpp` |
| `onLuaInit`: registers the `ModExample` table | `src/mod_example.cpp` |
| `onShutdown`: logs the totals | `src/mod_example.cpp` |
| Talkaction `!modexample` | `data/scripts/talkactions/mod_example.lua` |

Optional configuration in `config.lua`:

```lua
modExampleGreeting = "Hello from mod-example"
```

Expected log lines:

```
[modules] loaded: mod-example
[mod-example] started, greeting: "Hello from mod-example"
...
[mod-example] stopped: logins=1, experience=1234
```
