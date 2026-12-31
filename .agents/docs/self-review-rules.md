# Self-review rules

Canary rules for a review of your own change before a maintainer reviews it. The
[self-review skill](../../docs/development/self-review.md) reads this file; any other agent can
follow it too. Rules that already live elsewhere are linked, not repeated.

## Pinned review

Only for a review that writes the report for a pull request: the report must name a commit, so
uncommitted changes block it, except local-only files, and the fixes of a round are committed before
the next round. Any other review can read uncommitted changes.

## Read first

- [`AGENTS.md`](../../AGENTS.md): every section that matches a changed file is a checklist.
- [`CONTRIBUTING.md`](../../CONTRIBUTING.md): KV instead of new tables or storages, small pull requests.
- The page in [`docs/systems/`](../../docs/systems/README.md) of each system the change touches.

## How to review

- Report only a concrete failure: the input or state, the wrong result, and the line. No style notes;
  formatting runs in CI. No findings is a valid result.
- Trace the real path before you report or fix: callers, the Lua binding, both datapacks. A comment,
  a name or a bot finding is a claim to check, not a fact.
- Check that the change fixes the cause, in every path that has the same problem, and nothing else.
- Do not configure or build the server for the review. Say what was not tested.

## C++

- Pointers and callbacks: a creature, item or player can be gone, or replaced after a relog, when a
  scheduled task runs. See "Deferred Callback Lifetime Safety" in `AGENTS.md`.
- Threads: name the thread that runs the code (dispatcher, network, thread pool, monster compute
  workers). Async database queries run in the thread pool and their callbacks on the dispatcher. Shared
  game state changes only in serial dispatcher tasks. The parallel tasks of a creature may update its
  own AI state; the rest goes through `safeCall` or a dispatcher event.
- Numbers: check subtraction of unsigned values, multiplication before a cast, and values from Lua,
  the client or the database that become a smaller type.
- Hot paths (walk, think, combat, spectators, sending packets): no new allocation, copy of a
  container, database or KV access per call.
- New, removed or renamed files: CMake, `vcproj/canary.vcxproj` and the tests list.
- A changed Lua binding: its doc block and the generated files, see
  [the generator](../../docs/systems/lua-api-docgen.md).

## Lua and datapacks

- `addEvent` receives plain values, ids or positions, never a creature, item or player, and its
  callback captures none. The callback gets the object again and handles `nil`. A player id survives a
  relog: if the action belongs to the old session, stop the event on logout or check the session.
- Follow each changed function to its callers in `data`, `data-canary` and `data-otservbr-global`: a
  removed argument, return value or field fails only when the script runs.
- Look for an existing function in `data/libs` and in the
  [Lua API](../../docs/lua-api/lua_api.md) before a new helper.

## State, items and money

- Reload: `/reload scripts` runs the scripts again while players, monsters and NPCs stay in the world. Check
  that nothing is registered twice, lost, or still points to the old script.
- For each step that can fail (no space, no capacity, not enough money, logout, `nil`), write down
  what the player has before and after. Nothing may be lost, duplicated or charged twice.
- Follow saved data through logout, restart and a server crash, and check how data saved by the
  version before the change is read.
- Packets: the bytes must match for each supported client version, old clients included. See
  [multiprotocol](../../docs/systems/multiprotocol.md).

## Tests

- A new feature or a bug fix has an automated test that covers what changed. A unit test, a test of
  `tests/lua` or an integration test is enough when it can see the effect. When only a running server
  shows it, the test is a [self test](../../docs/development/self-tests.md).
- When no test covers a new feature or a bug fix and the pull request does not say why, report it as a
  finding: name the case and the kind of test that could cover it. For a self test, name the suite where
  it fits, or say that it needs a new one. If no automated test can cover the case, ask for the reason,
  such as "it needs a client". Without a pull request yet, the author adds the test or keeps the reason
  for its description.

## Pull request text

- Compare the title and description with the final diff. Remove what is no longer there; name every
  change that a player or server owner will notice.
- A test counts only if it ran. The author, not the agent, says what was tested in game. Suggest the
  cases the author did not test.
