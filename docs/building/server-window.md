# Server window (optional, Windows)

Canary can run in a small window instead of a console. It shows the log, the server
status and the online players, and offers the usual maintenance actions. It is
off by default: without it the build has no extra dependency and the server
behaves exactly as before.

| Classic theme | Modern theme |
| --- | --- |
| ![Dark window with the log and the online players side by side](images/server-window.png) | ![Light window with a side bar and the log](images/server-window-modern.png) |

## Enable it

### CMake

Use the preset, which turns on `FEATURE_GUI` and the `gui` vcpkg feature:

```bat
cmake --preset windows-release-gui
cmake --build --preset windows-release-gui --target canary
```

With another Windows preset, pass both options:

```bat
cmake --preset windows-release -DFEATURE_GUI=ON -DVCPKG_MANIFEST_FEATURES=gui
```

`VCPKG_MANIFEST_FEATURES` replaces the value of the preset. Keep what it already
has, for example `"-DVCPKG_MANIFEST_FEATURES=tests;gui"`.

### Visual Studio Solution

Open `vcproj/canary.sln`, choose the **Release-GUI** configuration next to
**Debug** and **Release**, and build. It is Release with the window, and creates
`canary-sln-gui.exe` in the repository root, next to the `canary-sln.exe` of
Release.

From the command line:

```bat
msbuild vcproj\canary.sln /p:Configuration=Release-GUI /p:Platform=x64
```

The first build installs its dependencies in `vcproj/vcpkg_installed/gui`, apart
from the other configurations. To debug with the window, pass `/p:FEATURE_GUI=true`
with the Debug configuration.

If the checkout uses the [shared build cache](../development/shared-build-cache.md),
run `tools/configure_shared_solution_cache.ps1` again to include the new
configuration. Debug with `/p:FEATURE_GUI=true` does not use that cache.

## Use it

| Action | What it does | Asks first |
| --- | --- | --- |
| Save | Runs the `onSave` global events and saves the server | No |
| Reload... | Saves, then reloads the chosen type, like `/reload`. Needs `allowReload = true` in `config.lua` | Yes |
| Broadcast... | Sends a message to every online player | The message box |
| Close server / Open server | Changes the game state, like `/closeserver` and `/openserver`. Closing disconnects the players, except staff, and saves | Closing only |
| Shut down | Same path as Ctrl+C: disconnects everyone, saves and ends the process | Yes |

- The window replaces the console that Windows opens for a double click, and its log
  also shows what scripts write with `print`. Started from a terminal or a script,
  the server keeps that console open and shows both.
- The X of the window asks to shut down. It never ends the process by itself.
- **Don't ask again** skips the question of Reload or Close server from then on.
  Settings brings it back. Shutting down always asks.
- **Settings** has two themes. **Classic** is dark, with the log and the players side by
  side. **Modern** is light, with a side bar and the players in a tab. Both have the same
  functions, and the change is immediate.
- **Settings** also changes the language, English or Portuguese, which follows
  Windows by default. The server log is not translated. The preferences belong to
  the Windows user and are kept in `%LOCALAPPDATA%\Canary\server-window.ini`.
- Scrolling up stops following the log; **Follow** or scrolling back down resumes.
- The window keeps the last 10,000 log lines. The complete log is in `logs/canary.log`,
  in the server folder, and **Open file** shows it. It continues from one run to the
  next. A file above 50 MB gets the date in its name when the server starts, and a new
  one begins. If it cannot be renamed, because another program holds it or that name is
  taken, it keeps growing until the next start. Nothing is deleted or overwritten, so
  remove old files when you no longer need them.
  What scripts `print` is only saved when the window replaced the console.
- If the server fails to start, the window stays open with the error until it is
  closed.
- The window opens whenever the server is built with it. If it cannot be created, or
  nobody could see it, the server logs a warning and carries on in the console. That is
  the case of a Windows service, or of a scheduled task that runs without a signed-in user.
- `canary.exe --no-gui` starts without the window.

| Reload question | Settings |
| --- | --- |
| ![Question before a reload, with the option not to ask again](images/server-window-reload.png) | ![Settings with the theme and the language](images/server-window-settings.png) |

The players in the Modern theme, in Portuguese:

![Tab with the online players, in Portuguese](images/server-window-portuguese.png)

`Save` does what the `/save` talkaction does, hirelings included. `Reload` saves
the same way first, like `/reload`.

## Design

The code is in `src/gui/`. The rest of the server only installs the log sink
(`LogWithSpdLog`) and creates the window (`CanaryServer::run`).

- **The window thread never touches the game.** The dispatcher publishes an
  immutable `ServerSnapshot` once per second. Requests wait in an `ActionQueue`
  that the dispatcher empties every 250 ms and runs as normal dispatcher events.
  The window thread must not call `Dispatcher::addEvent`, which only has queues
  for the main thread and the thread pool.
- **The window cannot hold the game back.** The sink copies the message into a
  bounded `LogBuffer`; the window swaps the whole buffer out. When it is full, the
  oldest entries are dropped and counted.
- **The file is written right away.** `LogFile` flushes each line on the thread that
  logs, as the console does, so the last lines before a crash are in the file.
- **The console is only closed once the window is open.** `ConsoleTakeover` acts when
  the server is the only process of the console. If the window is lost later, it
  opens a console again.
- **Shutdown order.** `CanaryServer::shutdown()` stops the dispatcher and the
  thread pool first. Then `ServerGui` stops and joins the window thread and closes
  the buffer, which disables the sink. The sink stays in the spdlog list because
  that list cannot be changed safely while other threads log.
- **A theme only arranges.** The log, the players, the buttons and the dialogs exist once.
  `drawClassic` and `drawModern` place them, and `theme.cpp` has the colors of each theme.
  The symbol comes from the icon of the program, and the icons and fonts from Windows.
- **Win32 and Direct3D 11.** Both are part of Windows, so Dear ImGui is the only
  dependency, and Direct3D falls back to software rendering (WARP) on servers
  without a graphics driver.

Linux is not supported yet: CMake rejects `FEATURE_GUI` there. Support needs:

- another implementation of `WindowBackend` (window, graphics and system language)
  and of `ConsoleTakeover`, whose sources end in `_win32.cpp`;
- another way to read `--no-gui` in `server_gui.cpp`, which uses the arguments kept
  by the Windows runtime, and another folder for the preferences in `settings.cpp`;
- the system fonts of that platform in `theme.cpp`. Without them the window uses the
  font of Dear ImGui, and text instead of icons;
- the libraries and sources of that platform in `src/gui/CMakeLists.txt`.

## License

[Dear ImGui](https://github.com/ocornut/imgui) is distributed under the MIT
license, which is compatible with the GPL-2.0 license of Canary. vcpkg downloads
it, so the repository has no copy of its code. Whoever distributes a binary built
with the window must include its license text, which vcpkg installs as
`share/imgui/copyright` inside the triplet directory.
