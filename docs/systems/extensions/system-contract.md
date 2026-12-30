# Extensions System Contract

This document describes what an extension may rely on and what the core
promises in return. Extensions are a proof of concept: the hook surface is
deliberately small, and it is not a stable ABI.

## Goals

- Let server code that is too heavy for Lua live in its own folder under
  `extensions/`, compiled into the server, without edits inside the core sources.
- Keep the core clean: everything is behind the `FEATURE_EXTENSIONS` CMake option
  (default OFF), and a build with the option OFF is the same as without this
  system, apart from two call sites spelled differently.
- Use one event catalogue for Lua and C++: a C++ extension subscribes to the
  existing `EventsCallbacks` events, not to a second list of hooks.
- Make the cost of every C++ subscription visible.

## Main Entry Points

- `extensions/CMakeLists.txt`, `extensions/ExtensionsLoader.cpp.in`
- `src/extensions/extensions.hpp`
- `src/extensions/extensions.cpp`
- `src/lua/callbacks/event_signatures.hpp`
- `src/lua/callbacks/events_callbacks.hpp` (the typed overloads)
- `src/canary_server.cpp` (loading, `onLuaInit`, `onStartup`, extension scripts)
- `src/game/functions/game_reload.cpp` (extension scripts on `/reload scripts`)
- `src/game/game.cpp` (`onShutdown`)
- `extensions/ext-example/` (the reference extension)

## External Contract

### Layout and build

```text
extensions/<name>/src/**.cpp            compiled into the core target
extensions/<name>/data/scripts/**.lua   revscripts, optional
extensions/<name>/extension.cmake          extra build settings, optional
```

With `-DFEATURE_EXTENSIONS=ON` (presets `linux-release-extensions`,
`windows-release-extensions`, `linux-debug-extensions`), every folder under
`extensions/` that has a `src/` directory is an extension and is compiled in,
unless `EXTENSIONS_DISABLED` names it. That CMake cache variable is a semicolon
separated list of folder names; it defaults to `ext-example`, and
`linux-debug-extensions` sets it to an empty value so that CI compiles the
example. An extension that is left out has no entry point call and its scripts
are not loaded. CMake generates
`ExtensionsLoader.cpp`, which calls `AddExtension_<name>(ExtensionContext &)` for every
extension in alphabetical order (`-` in the folder name becomes `_`; two folders
that map to the same entry point, such as `mod-a` and `mod_a`, stop the
configure step with an error naming both). There are no static initialisers.
Extension sources are not merged into the core unity batches. The folder list is
globbed with `CONFIGURE_DEPENDS`, so a new extension folder is picked up by the
next build without re-running CMake by hand.

Extensions build through the CMake presets only. The Visual Studio
solution in `vcproj/` lists the core registry files (so the tree still builds
there with the option OFF) but does not define `FEATURE_EXTENSIONS` and does not
list extension sources.

### What an extension may rely on

- The three lifecycle points below, in that order.
- The events declared in `event_signatures.hpp`, with the argument types
  declared there.
- Every public core API, as it is at the revision the extension is built with.

### What an extension may not rely on

- Private members, static initialisation order, or the order between extensions
  beyond "alphabetical".
- Hook stability across core versions. Extensions are source, rebuilt with the
  tree; an event's signature can change and the extension stops compiling, which
  is the intended failure mode.
- `/reload` of C++ code. There is no dynamic loading.

### Lifecycle

| Callback | When | Thread |
|---|---|---|
| entry point `AddExtension_<name>` | startup, before the datapack is loaded; register callbacks only; an exception fails the server start | dispatcher |
| `onLuaInit(lua_State *)` | once, with the global Lua state, before the first core or datapack script is loaded; an exception fails the server start | dispatcher |
| `onStartup()` | after the map is loaded, once; an exception stops the startup (the later extensions are not started) and fails the server start with the extension's name, and the `onShutdown` callbacks of the started extensions run on the dispatcher before the server stops; a callback that starts the shutdown also stops the startup, and the running callback is released only after it returns | dispatcher |
| `onShutdown()` | first step of `GAME_STATE_SHUTDOWN`, before players are kicked and saved, or right after a failed startup (no players exist then), in reverse extension order, once, and only for extensions that the startup reached, with or without an `onStartup` callback (also if it threw); an exception is logged and the next callback runs, so the saves always happen | dispatcher |

`Game::dieSafely()` calls `shutdown()` directly and skips `onShutdown`. That is
a crash path; an extension must not depend on `onShutdown` for data integrity.

### Events

An extension subscribes with `ExtensionContext::subscribe<EventCallback_t::x>(fn)`.
`fn` must be callable as `EventSignature<x>::Fn`; a wrong signature does not
compile. Subscribers run after the Lua callbacks of the same event, on the
thread that dispatches it. For events dispatched through `checkCallback<E>()`
or `dispatchReturnValue<E>()`, returning `false` cancels the action; for
`executeCallback<E>()` the result is ignored.

A subscriber should not throw. If it does, the exception is caught and logged
by the dispatch (`[extensions] a subscriber of <event> threw: ...`) and the
subscriber counts as having returned `false`, as a Lua callback with a script
error does: `checkCallback<E>()` / `dispatchReturnValue<E>()` refuse the action
and stop there, `executeCallback<E>()` runs the next subscriber. The exception
never reaches the engine call site.

If a subscriber starts the shutdown (and so `runShutdown()` releases the
subscribers) while the event is being dispatched, the running dispatch calls no
further subscriber and the list is released when the outermost dispatch of
that event returns; the running subscriber is never destroyed under itself.

`playerOnGainExperience` runs at the start of `Player::addExperience`. Its `exp`
is the value before the bonuses, not the experience the player receives:
the event `playerOnCalculateExperience`
(`data/scripts/eventcallbacks/player/on_calculate_experience.lua`: XP boost, stamina,
low level bonus, base rate and others) and then the hazard and animus mastery
bonuses are applied after it. A subscriber that changes `exp` changes the input
of those bonuses. No event carries the final value yet.

Only call sites that use the typed form (`executeCallback<E>(args...)`) reach
C++ subscribers. Old-style call sites (`executeCallback(E, args...)`) run the
Lua callbacks only.

### Script folder

`extensions/<name>/data/scripts` is loaded with `Scripts::loadScripts` after the
datapack scripts, monsters and NPCs, and again by
`GameReload::reloadScripts()` (which `/reload scripts`, `/reload all` and the
vocation reload go through) after it has rebuilt the monster, NPC and item
registries, so what an extension script registers there is kept.
`data/scripts/lib` (nested folders included) is loaded first as libraries.
Then each other subfolder is loaded in name order, so no library file runs
twice. A `.lua` file directly in `data/scripts` is not loaded (a warning names
it), and, as in the core, a file whose folder is named `events` is not loaded
as a revscript. A failed extension script makes `/reload scripts` report
failure. `/reload monsters` (also run as a
step of `/reload all`, after the script step) clears the monster types, runs
the core `scripts/lib` again and reloads the datapack monster folder; it does
not reload extension scripts, so a monster type registered by an extension script is lost until
the next `/reload scripts`, exactly like one registered by a datapack
revscript. The path is
relative to the server's working directory: a deployment must ship `extensions/`
next to `config.lua`.

### Configuration

The core will not add `ConfigManager` keys for extensions. Each extension
keeps its settings in its own file, `extensions/<name>/config.lua`, optionally
shipped as `config.lua.dist`. Extensions do not share a key namespace, and
adding or updating one never touches the operator's `config.lua`. `ext-example`
reads its file in a private Lua state. A small loader helper for that file is a
planned follow-up.

### SQL

An extension that needs tables ships `.sql` files that the operator applies. The
core does not run extension migrations.

## Internal Contract

### Adding a C++-visible event

1. Add one line to `event_signatures.hpp`:
   `CANARY_EVENT(eventName, Cold|Warm|Hot, argument types...);`
2. Convert its call site(s) from `executeCallback(EventCallback_t::x, args...)`
   to `executeCallback<EventCallback_t::x>(args...)` (same for `checkCallback`
   and `dispatchReturnValue`).

The call site's arguments are checked against the declared types at compile
time, with the option ON or OFF. An event without a `CANARY_EVENT` line cannot
be used in the typed form.

### Hot paths

Every declared event has a cost class:

- `Cold`: rare (login, logout, startup).
- `Warm`: once per gameplay action (experience, an item moved).
- `Hot`: per tick, per step, per attack.

`subscribe()` refuses a `Hot` event at compile time. `subscribeHot(fn,
"reason")` accepts it and logs the extension name, the event and the reason at
startup, so an operator can see who asked for it. Prefer, in this order: a
`Cold`/`Warm` event; a dispatcher event scheduled by the extension itself; a
`Hot` subscription. This PoC declares no `Hot` event and offers no per-packet
or per-node event.

### Cost on the core

- A call site that is not converted: unchanged.
- A converted call site, option OFF: an inline forward to the old template.
- A converted call site, option ON, no subscriber: the old path plus one empty
  vector check.
- With subscribers: a depth counter and a flag check per subscriber; the
  `try` blocks cost nothing unless a subscriber throws.

### Callback lifetime

- The registry owns every callback and every event subscriber and releases all
  of them in `Extensions::runShutdown()`, an explicit, idempotent drain; no
  cleanup depends on static destruction order.
- A callback must not capture a raw `this` or a reference to an object that can
  die before shutdown. Extension state is owned by the extension (a static object, or
  a `std::shared_ptr` captured by value).
- An extension that schedules dispatcher or timer events cancels them in its
  `onShutdown`, and its deferred callbacks follow the rules in `AGENTS.md`
  (weak pointers or re-resolvable ids, never raw `this`).

### Reload

- The global Lua state is never closed by `/reload`, so tables registered in
  `onLuaInit` survive. The state is created lazily (`LuaEnvironment::getLuaState()`
  / `initState()`), and `CanaryServer::loadModules()` creates it if needed right
  before it calls `onLuaInit`, so `onLuaInit` is called from there, not from
  `LuaEnvironment::initState()`. A future change that rebuilds the state must
  call `Extensions::runLuaInit()` again.
- `/reload scripts` clears all revscripts and the Lua event callbacks, then
  reloads the datapack folders and the extension script folders.
- C++ subscriptions are not touched by any reload.
- An extension that keeps Lua function references (registry refs) across a reload
  must re-resolve them after it.

## Maintenance Rules

- Do not edit the three existing dispatch templates in `events_callbacks.hpp`
  to serve C++ subscribers; add to the typed overloads instead.
- Do not add a C++ hook outside `EventsCallbacks` for something that is also a
  Lua event.
- Do not convert a call site without a `CANARY_EVENT` line, and do not declare
  a per-tick event as `Cold` or `Warm`.
- Keep every core call into `Extensions` behind `#ifdef FEATURE_EXTENSIONS`.
- New core files are listed in the CMake lists and in `vcproj/canary.vcxproj`
  (extension sources are not: extensions are CMake-only).

## Validation Checklist

```bash
cmake --preset linux-release && cmake --build --preset linux-release
cmake --preset linux-release-extensions && cmake --build --preset linux-release-extensions
cmake --preset linux-debug-extensions && cmake --build --preset linux-debug-extensions
ctest --test-dir build/linux-debug-extensions -R "Extensions|NativeEventSubscribers"
```

Runtime validation with `ext-example` (compiled by `linux-debug-extensions`, or
with `-DEXTENSIONS_DISABLED=`):

- the log shows `[extensions] loaded: ext-example` and `[ext-example] started`;
- `!extexample` answers, and still answers after `/reload scripts` and
  `/reload all`, with the counters kept;
- logging in and gaining experience move the counters (the experience counter by
  the amount before bonuses);
- a clean shutdown logs `[ext-example] stopped: ...` before the players are
  saved.

## Review Guidance

Ask for a reason before accepting changes that:

- move a lifecycle call to another point of the startup or shutdown sequence;
- make a subscription possible without a declared signature (`std::any`,
  `type_index`, variadic `void *`);
- add a run-time type check on the dispatch path;
- declare a `Hot` event without measuring the converted call site.
