# Canary-specific guidance

The global Git, commit, PR, C++ header, exception, and documentation policies apply. This file only records Canary-specific gates.

## Recurring Defect Prevention

- For a reusable defect, inspect analogous paths by behavior and ownership, fix confirmed siblings atomically, and keep the audit proportional; do not turn a one-off into a speculative refactor.
- Decide whether tooling makes recurrence impossible. If not, add a narrow rule to the nearest `AGENTS.md` that states the unsafe pattern, required alternative, and validation rather than incident history.
- Prefer enforceable safeguards—types, helpers, static checks, architecture docs, or focused tests—especially for lifetime, arithmetic, identity, ownership, bounds, and cancellation escapes.

## Combat, Currency, and Catalog Validation

- Combat transformations must read and write the matching damage component; never use a primary amount to calculate a secondary result or overwrite an already computed primary result. Validate unequal components, secondary-only effects, and both components together.
- Validate player-entered money as finite, positive, integral, and within the accepted range before monetary bindings or mutations. Exercise rejected values and successful operations; preserve explicitly supported nonnumeric commands such as `all`.
- Game Store offer IDs must match the advertised registered item, mount, or outfit, and quantity fields must match the purchase handler's `count` or `charges` contract. Validate the real catalog through delivery helpers against the relevant registrations; XML absence alone does not prove an asset-backed item invalid.

## Deferred Callback Lifetime Safety

- Assume scheduled, deferred, timer, and worker callbacks can outlive their source object or state.
- Never capture raw `this`, references, iterators, or mutable-container pointers across that boundary. Use immutable values plus `std::weak_ptr` or re-resolvable identity validated with the original identity, generation, epoch, or session token.
- Removal, replacement, reload, or reinterpretation must cancel pending work or advance a checked generation. Callback-owning types are non-movable unless moving cancels or safely rebinds every event.
- Use bounded arithmetic for intervals; stale work must become a no-op before gameplay, Lua, combat, movement, persistence, or client output. Cover destroyed/replaced owners, reused IDs, shutdown, and ownership transfer where practical.

## Network Output Safety

- Never let peer-paced state grow without a bound: per-connection output queues, buffers, and graceful-close drains must have a size or time limit that force-closes the connection.
- Touch the socket, its timers, and `messageQueue` only under `connectionLock`. Mutate or merge only queued entries the io thread cannot be encoding or writing (never the queue front), and only through `OutputMessage::tryAppend`.
- Keep outbound frames within `MAX_PROTOCOL_BODY_LENGTH` and its `outputmessage.hpp` headroom `static_assert`; compression may only replace a payload with complete, strictly smaller output.
- Validate with `ConnectionWriteDiagnosticsTest` and the `ConnectionTransportTest` frame/compression cases, including overflow, close-deadline, and maximum-frame encoding.

## Test Access to Private Members

- Never `#define private public` (or `protected`) around a header whose private static members or member functions a test uses: MSVC encodes access in decorated names, so `canary_ut` fails to link on Windows. Befriend the fixture and expose accessors from it; validate by linking the `windows-release-enabled-tests` preset.

## Static Ownership Lifetime Safety

- Never rely on cross-translation-unit static destruction order for caches, registries, or other global owners of gameplay objects. Prefer runtime-owned state; when global ownership is unavoidable, provide an explicit idempotent drain during controlled shutdown.
- Stop and join every producer and consumer before draining global ownership, and release retained objects while all services their destructors may access are still alive. Validate shutdown with retained entries and lifetime instrumentation where practical.

## Canary build discipline

- Before an authorized local build, read `docs/building/local-validation.md`; its maintained entry-point, environment, preset, cache, and MSVC Ninja workflow is mandatory.
- C++ source/header additions, removals, and renames must update every maintained entry: the relevant CMake list, server `vcproj/canary.vcxproj`, and test CMake list when applicable.

### MSVC Ninja dependency tracking

- Before configuring, repairing, or auditing an MSVC Ninja build, read `docs/building/local-validation.md#msvc-ninja-dependency-tracking`. Its code-page, launcher, dependency-log, and concurrency rules remain mandatory.

## Precompiled Header Policy

- `src/pch.hpp` owns broad shared standard includes; do not duplicate an unguarded PCH include.
- Headers must declare their public dependencies. When a source needs a PCH-provided include without PCH, guard it with `#ifndef USE_PRECOMPILED_HEADERS`; add broad includes to the PCH with the same local fallback.

## Lua Shared Userdata Gate

- Before changing `std::shared_ptr` Lua userdata, read `docs/systems/lua-shared-userdata.md` and use its typed trait, registration, and push helpers.
- Never combine shared `pushUserdata` with a manual metatable, use a weak metatable for shared userdata, or wrap a borrowed object without a no-op deleter. Run the document's two `rg` checks and investigate every match.

## Docker Quickstart Policy

- For quickstart changes, read `docs/docker/quickstart-for-beginners.md` and `docker/DOCKER.md`; keep CI/build, development, and user quickstart responsibilities separate.
- The default client path is `login-server` at `http://localhost:8088/login`, never MyAAC `login.php`. MyAAC remains website/admin-only, uses `slawkens/myaac` `2.x`, and keeps `http://localhost:8080`; public config stays `CANARY_*`, and the quickstart uses the published Canary runtime image.
