# Native Modules System Contract

This document describes what a native module may rely on and what the core
promises in return. Native modules are a proof of concept: the hook surface is
deliberately small, and it is not a stable ABI.

## Goals

- Let server code that is too heavy for Lua live in its own folder under
  `modules/`, compiled into the server, without edits inside the core sources.
- Keep the core clean: everything is behind the `FEATURE_MODULES` CMake option
  (default OFF), and a build with the option OFF is the same as without this
  system, apart from two call sites spelled differently.
- Use one event catalogue for Lua and C++: a C++ module subscribes to the
  existing `EventsCallbacks` events, not to a second list of hooks.
- Make the cost of every C++ subscription visible.

## Main Entry Points

- `modules/CMakeLists.txt`, `modules/ModulesLoader.cpp.in`
- `src/modules_native/native_modules.hpp`
- `src/modules_native/native_modules.cpp`
- `src/lua/callbacks/event_signatures.hpp`
- `src/lua/callbacks/events_callbacks.hpp` (the typed overloads)
- `src/canary_server.cpp` (loading, `onLuaInit`, `onStartup`, module scripts)
- `src/game/functions/game_reload.cpp` (module scripts on `/reload scripts`)
- `src/game/game.cpp` (`onShutdown`)
- `modules/mod-example/` (the reference module)

## External Contract

### Layout and build

```text
modules/<name>/src/**.cpp            compiled into the core target
modules/<name>/data/scripts/**.lua   revscripts, optional
modules/<name>/module.cmake          extra build settings, optional
```

With `-DFEATURE_MODULES=ON` (presets `linux-release-modules`,
`windows-release-modules`, `linux-debug-modules`), every folder under
`modules/` that has a `src/` directory is a module. CMake generates
`ModulesLoader.cpp`, which calls `AddModule_<name>(ModuleContext &)` for every
module in alphabetical order (`-` in the folder name becomes `_`; two folders
that map to the same entry point, such as `mod-a` and `mod_a`, stop the
configure step with an error naming both). There are no static initialisers.
Module sources are not merged into the core unity batches. The folder list is
globbed with `CONFIGURE_DEPENDS`, so a new module folder is picked up by the
next build without re-running CMake by hand.

Native modules build through the CMake presets only. The Visual Studio
solution in `vcproj/` lists the core registry files (so the tree still builds
there with the option OFF) but does not define `FEATURE_MODULES` and does not
list module sources.

### What a module may rely on

- The three lifecycle points below, in that order.
- The events declared in `event_signatures.hpp`, with the argument types
  declared there.
- Every public core API, as it is at the revision the module is built with.

### What a module may not rely on

- Private members, static initialisation order, or the order between modules
  beyond "alphabetical".
- Hook stability across core versions. Modules are source, rebuilt with the
  tree; an event's signature can change and the module stops compiling, which
  is the intended failure mode.
- `/reload` of C++ code. There is no dynamic loading.

### Lifecycle

| Callback | When | Thread |
|---|---|---|
| entry point `AddModule_<name>` | startup, before the datapack is loaded; register callbacks only; an exception fails the server start | dispatcher |
| `onLuaInit(lua_State *)` | once, with the global Lua state, before the first core or datapack script is loaded; an exception fails the server start | dispatcher |
| `onStartup()` | after the map is loaded, once; an exception stops the startup (the later modules are not started) and fails the server start with the module's name | dispatcher |
| `onShutdown()` | first step of `GAME_STATE_SHUTDOWN`, before players are kicked and saved, in reverse module order, once, and only for modules whose `onStartup` was called (also if it threw); an exception is logged and the next callback runs, so the saves always happen | dispatcher |

`Game::dieSafely()` calls `shutdown()` directly and skips `onShutdown`. That is
a crash path; a module must not depend on `onShutdown` for data integrity.

### Events

A module subscribes with `ModuleContext::subscribe<EventCallback_t::x>(fn)`.
`fn` must be callable as `EventSignature<x>::Fn`; a wrong signature does not
compile. Subscribers run after the Lua callbacks of the same event, on the
thread that dispatches it. For events dispatched through `checkCallback<E>()`
or `dispatchReturnValue<E>()`, returning `false` cancels the action; for
`executeCallback<E>()` the result is ignored.

A subscriber should not throw. If it does, the exception is caught and logged
by the dispatch (`[modules] a subscriber of <event> threw: ...`) and the
subscriber counts as having returned `false`, as a Lua callback with a script
error does: `checkCallback<E>()` / `dispatchReturnValue<E>()` refuse the action
and stop there, `executeCallback<E>()` runs the next subscriber. The exception
never reaches the engine call site.

If a subscriber starts the shutdown (and so `runShutdown()` releases the
subscribers) while the event is being dispatched, the running dispatch calls no
further subscriber and the list is released when the outermost dispatch of
that event returns; the running subscriber is never destroyed under itself.

Only call sites that use the typed form (`executeCallback<E>(args...)`) reach
C++ subscribers. Old-style call sites (`executeCallback(E, args...)`) run the
Lua callbacks only.

### Script folder

`modules/<name>/data/scripts` is loaded with `Scripts::loadScripts` after the
datapack scripts, monsters and NPCs, and again by
`GameReload::reloadScripts()` (which `/reload scripts`, `/reload all` and the
vocation reload go through) after it has rebuilt the monster, NPC and item
registries, so what a module script registers there is kept. As in the core,
`data/scripts/lib` is loaded first as libraries, and a file whose folder is
named `events` is not loaded as a revscript. `/reload monsters` (also run as a
step of `/reload all`, after the script step) reloads only the datapack
monster folder: a monster type registered by a module script is lost until
the next `/reload scripts`, exactly like one registered by a datapack
revscript. The path is
relative to the server's working directory: a deployment must ship `modules/`
next to `config.lua`.

### Configuration

The core has no per-module configuration. A module may read its own keys from
`config.lua` in a private Lua state (`mod-example` does), or ship its own file.

### SQL

A module that needs tables ships `.sql` files that the operator applies. The
core does not run module migrations.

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
"reason")` accepts it and logs the module name, the event and the reason at
startup, so an operator can see who asked for it. Prefer, in this order: a
`Cold`/`Warm` event; a dispatcher event scheduled by the module itself; a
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
  of them in `NativeModules::runShutdown()`, an explicit, idempotent drain; no
  cleanup depends on static destruction order.
- A callback must not capture a raw `this` or a reference to an object that can
  die before shutdown. Module state is owned by the module (a static object, or
  a `std::shared_ptr` captured by value).
- A module that schedules dispatcher or timer events cancels them in its
  `onShutdown`, and its deferred callbacks follow the rules in `AGENTS.md`
  (weak pointers or re-resolvable ids, never raw `this`).

### Reload

- The global Lua state is never closed by `/reload`, so tables registered in
  `onLuaInit` survive. The state already exists when the modules are added
  (core singletons create it while the server object is built), so
  `onLuaInit` is called from `CanaryServer::loadModules()`, not from
  `LuaEnvironment::initState()`. A future change that rebuilds the state must
  call `NativeModules::runLuaInit()` again.
- `/reload scripts` clears all revscripts and the Lua event callbacks, then
  reloads the datapack folders and the module script folders.
- C++ subscriptions are not touched by any reload.
- A module that keeps Lua function references (registry refs) across a reload
  must re-resolve them after it.

## Maintenance Rules

- Do not edit the three existing dispatch templates in `events_callbacks.hpp`
  to serve C++ subscribers; add to the typed overloads instead.
- Do not add a C++ hook outside `EventsCallbacks` for something that is also a
  Lua event.
- Do not convert a call site without a `CANARY_EVENT` line, and do not declare
  a per-tick event as `Cold` or `Warm`.
- Keep every core call into `NativeModules` behind `#ifdef FEATURE_MODULES`.
- New core files are listed in the CMake lists and in `vcproj/canary.vcxproj`
  (module sources are not: modules are CMake-only).

## Validation Checklist

```bash
cmake --preset linux-release && cmake --build --preset linux-release
cmake --preset linux-release-modules && cmake --build --preset linux-release-modules
cmake --preset linux-debug-modules && cmake --build --preset linux-debug-modules
ctest --test-dir build/linux-debug-modules -R "NativeModules|NativeEventSubscribers"
```

Runtime validation with `mod-example`:

- the log shows `[modules] loaded: mod-example` and `[mod-example] started`;
- `!modexample` answers, and still answers after `/reload scripts` and
  `/reload all`, with the counters kept;
- logging in and gaining experience move the counters;
- a clean shutdown logs `[mod-example] stopped: ...` before the players are
  saved.

## Review Guidance

Ask for a reason before accepting changes that:

- move a lifecycle call to another point of the startup or shutdown sequence;
- make a subscription possible without a declared signature (`std::any`,
  `type_index`, variadic `void *`);
- add a run-time type check on the dispatch path;
- declare a `Hot` event without measuring the converted call site.
