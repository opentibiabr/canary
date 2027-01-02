# Canary-specific guidance

The global Git, commit, PR, C++ header, exception, and documentation policies apply. This file only records Canary-specific gates.

## Reviewing Changes

- When asked to review or self-review a change, also read `.agents/docs/self-review-rules.md`.

## World map

- Before you read, edit or review `data-otservbr-global/world/map`, read `.agents/skills/world-map/SKILL.md`.

## Recurring Defect Prevention

- For a reusable defect, inspect analogous paths by behavior and ownership, fix confirmed siblings atomically, and keep the audit proportional; do not turn a one-off into a speculative refactor.
- Decide whether tooling makes recurrence impossible. If not, add a narrow rule to the nearest `AGENTS.md` that states the unsafe pattern, required alternative, and validation rather than incident history.
- Prefer enforceable safeguards—types, helpers, static checks, architecture docs, or focused tests—especially for lifetime, arithmetic, identity, ownership, bounds, and cancellation escapes.
- For user-facing local dates, format a local `std::tm` obtained with `localtime_r` (Linux) or `localtime_s` (Windows), rather than a `system_clock::time_point`. Check the conversion result before formatting. Test whole-second output, non-UTC calendar boundaries, and failed conversions.
- Send gameplay skill advances through `sendSkillAdvance`. Verify the event-specific IDs against the client decoder and cover the emitted packet bytes when changing the mapping.

## Combat, Currency, and Catalog Validation

- Cyclopedia donation debits, totals and audits must commit together in the existing protobuf `kv_store`. Use `CyclopediaStorage` for `cyclopedia.atomic.*`; never put this transaction-owned keyspace in the global KV write-back cache or recreate the legacy tables at runtime. Preserve source SQL during migration, reject conflicting imports, and validate migration rollback, restart persistence and stale-owner behavior.

- Combat transformations must read and write the matching damage component; never use a primary amount to calculate a secondary result or overwrite an already computed primary result. Validate unequal components, secondary-only effects, and both components together.
- Validate player-entered money as finite, positive, integral, and within the accepted range before monetary bindings or mutations. Exercise rejected values and successful operations; preserve explicitly supported nonnumeric commands such as `all`.
- Game Store offer IDs must match the advertised registered item, mount, or outfit, and quantity fields must match the purchase handler's `count` or `charges` contract. Validate the real catalog through delivery helpers against the relevant registrations; XML absence alone does not prove an asset-backed item invalid.

## Server self tests

- A change in the behavior of a system that has a suite in `data/selftest/suites` updates that suite. Read `docs/development/self-tests.md`.
- A new feature or a bug fix also adds a self test when only a running server shows its effect and no other automated test covers it. Cover the real case that a player or a script meets, and see the test fail without the change. When a self test cannot cover it, say why in the pull request.

## Deferred Callback Lifetime Safety

- Assume scheduled, deferred, timer, and worker callbacks can outlive their source object or state.
- Never capture raw `this`, references, iterators, or mutable-container pointers across that boundary. Use immutable values plus `std::weak_ptr` or re-resolvable identity validated with the original identity, generation, epoch, or session token.
- Removal, replacement, reload, or reinterpretation must cancel pending work or advance a checked generation. Callback-owning types are non-movable unless moving cancels or safely rebinds every event.
- Use bounded arithmetic for intervals; stale work must become a no-op before gameplay, Lua, combat, movement, persistence, or client output. Cover destroyed/replaced owners, reused IDs, shutdown, and ownership transfer where practical.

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

## Declaration Parameter Order

- A definition names its parameters as its declaration does, in the same order. Same-typed parameters reordered in either one still compile, and a call written against one passes values the body reads under the other's names; before reordering a call's arguments to match a declaration, read the definition.
- Validate with `cppcheck --enable=warning -I src` on the files that define the changed functions: each changed `.cpp`, and for a changed header the `.cpp` that defines its functions, or the header itself where it defines them. It reports a reorder as `funcArgOrderDifferent`, which it misses without `-I src`.

## Lua Shared Userdata Gate

- Before changing `std::shared_ptr` Lua userdata, read `docs/systems/lua-shared-userdata.md` and use its typed trait, registration, and push helpers.
- Never combine shared `pushUserdata` with a manual metatable, use a weak metatable for shared userdata, or wrap a borrowed object without a no-op deleter. Run the document's two `rg` checks and investigate every match.

## Docker Quickstart Policy

- For quickstart changes, read `docs/docker/quickstart-for-beginners.md` and `docker/DOCKER.md`; keep CI/build, development, and user quickstart responsibilities separate.
- The default client path is `login-server` at `http://localhost:8088/login`, never MyAAC `login.php`. MyAAC remains website/admin-only, uses `slawkens/myaac` `2.x`, and keeps `http://localhost:8080`; public config stays `CANARY_*`, and the quickstart uses the published Canary runtime image.
- Bazaar ownership transfer must await a committed final character save and seal the old session under the same persistence lock. Retain failed logout saves until retry; queued and direct old-session saves must not write after transfer. Queued login and reconnect must revalidate the authenticated account against the loaded character owner. Discovery must opt in only from the owning creature walk task, never from pushes, Lua moves or the teleport animation flag; validate adjacent native/script teleports and door rollback.

## Store delivery validation

- Store bundles must validate every registered component and prepare all owner-bound decoration kits before charging or granting cosmetics. A delivery, unlock or payment failure must remove the kits and restore the exact prior cosmetics; the purchase is charged once. Validate with `tests/lua/test_store_bundles.lua`.
- House and bed Store offers must check `ITEM_DECORATION_KIT` space for every part, bind every kit to its buyer, and remove new kits on failure. Record summaries only after payment. Validate with `tests/lua/test_store_house_purchase.lua` and `tests/lua/test_store_house_catalog.lua`.
- Ownership checks for purchases and rollback must use `hasOutfit(lookType, addon, true)` and `hasMount(mountId, true)`, never access-based wearability.
