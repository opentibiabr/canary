# ext-example

A minimal extension, built only with `-DFEATURE_EXTENSIONS=ON`.

It counts the logins and the experience gained since the server started, through
two typed event subscriptions (`playerOnLoginComplete`, `playerOnGainExperience`),
exposes the counters to Lua as `ExtExample.getStats()` and ships the talkaction
`!extexample`.

| Piece | Where |
|---|---|
| Entry point `AddExtension_ext_example` | `src/ext_example.cpp` |
| `onStartup`: reads the optional `extExampleGreeting` key from `config.lua` | `src/ext_example.cpp` |
| Two event subscriptions | `src/ext_example.cpp` |
| `onLuaInit`: registers the `ExtExample` table | `src/ext_example.cpp` |
| `onShutdown`: logs the totals | `src/ext_example.cpp` |
| Talkaction `!extexample` | `data/scripts/talkactions/ext_example.lua` |

Optional configuration in `config.lua`:

```lua
extExampleGreeting = "Hello from ext-example"
```

Expected log lines:

```
[extensions] loaded: ext-example
[ext-example] started, greeting: "Hello from ext-example"
...
[ext-example] stopped: logins=1, experience=1234
```
