# Server window (Windows)

On Windows, Canary runs in a small window instead of a console. It shows the log, the
server status and the online players, and offers the usual maintenance actions. Start
the server with `--no-gui` to use the console, or [build without it](#build-without-it).
Other systems do not have the window.

| Dark theme, Panels layout | Light theme, Sidebar layout |
| --- | --- |
| ![Dark window with the log and the online players side by side](images/server-window.png) | ![Light window with a side bar and the log](images/server-window-light.png) |

## Build without it

Windows builds have the window by default. Without it, the build does not need Dear
ImGui and the server only uses the console.

With CMake, use the preset without it, or pass `-DFEATURE_GUI=OFF` to another Windows
preset:

```bat
cmake --preset windows-release-console
cmake --build --preset windows-release-console --target canary
```

With the Visual Studio Solution, set `FEATURE_GUI` to `false` in `vcproj/settings.props`,
or pass it in the command line:

```bat
msbuild vcproj\canary.sln /p:Configuration=Release /p:Platform=x64 /p:FEATURE_GUI=false
```

This installs its dependencies in `vcproj/vcpkg_installed/no-gui` and does not use the
[shared build cache](../development/shared-build-cache.md). If the checkout already used
that cache before the window existed, run `tools/configure_shared_solution_cache.ps1` again.

## Use it

| Action | What it does | Asks first |
| --- | --- | --- |
| Save | Runs the `onSave` global events and saves the server | No |
| Reload... | Saves, then reloads the chosen type, like `/reload`. Needs `allowReload = true` in `config.lua` | Yes |
| Broadcast... | Sends a message to every online player | The message box |
| Close server / Open server | Changes the game state, like `/closeserver` and `/openserver`. Closing disconnects the players, except staff, and saves | Closing only |
| Shut down | Same path as Ctrl+C: disconnects everyone, saves and ends the process | Yes |

- A double click opens only the window, and its log also shows what scripts write with
  `print`. Before Windows 11 24H2 and Windows Server 2025, Windows opens a console
  first, and the window replaces it. Started from a terminal or a script,
  the server keeps that console open and shows both.
- For a few seconds after Save, Reload and Broadcast, the place of the server status says
  how it went.
- The X of the window asks to shut down. It never ends the process by itself.
- **Don't ask again** skips the question of Reload or Close server from then on.
  Settings brings it back. Shutting down always asks.
- **Settings** has the theme and the layout, and any theme works with any layout. The
  theme is **Dark**, the default, or **Light**. The **Panels** layout, the default, has the
  log and the players side by side. **Sidebar** has the actions in a side bar and the
  players in a tab. Both have the same functions, and the change is immediate.
- **Settings** also changes the language, English or Portuguese, which follows
  Windows by default. The server log is not translated. The preferences belong to
  the Windows user and are kept in `%LOCALAPPDATA%\Canary\server-window.ini`.
- The window opens with the size and position it had, maximized or not. If that place is
  no longer on a screen, it opens with the default size.
- **Follow** keeps the newest lines in view, and the choice is kept for the next start.
  Scrolling up only pauses it, until you go back to the end or click it.
- Drag the mouse over the log to select, and press Ctrl+C or right-click to copy. A double
  click selects a word, Shift+click extends the selection, and Ctrl+A selects every line
  shown. A selection in one line copies only that text. With several lines, it copies the
  whole lines with their time and level. The log stays still while something is selected,
  until you click it. The **Copy** button copies the selection, or every line shown.
- The window keeps the last 10,000 log lines. The complete log is in `logs/canary.log`,
  in the server folder, and **Open file** shows it. It continues from one run to the
  next. A file above 50 MB gets the date in its name when the server starts, and a new
  one begins. If it cannot be renamed, because another program holds it or that name is
  taken, it keeps growing until the next start. Nothing is deleted or overwritten, so
  remove old files when you no longer need them.
  What scripts `print` is only saved when the window replaced the console.
  A build with the window also writes this file when it runs with `--no-gui`.
- If the server fails to start, the window stays open with the error until it is
  closed.
- The window opens whenever the server is built with it. If it cannot be created, or
  nobody could see it, the server logs a warning and carries on in the console. That is
  the case of a Windows service, or of a scheduled task that runs without a signed-in user.
- `canary.exe --no-gui` starts without the window.

| Reload question | Settings |
| --- | --- |
| ![Question before a reload, with the option not to ask again](images/server-window-reload.png) | ![Settings with the theme, the layout and the language](images/server-window-settings.png) |

The players in the Sidebar layout, in Portuguese:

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
  the server is the only process of the console. If the window cannot be opened or is
  lost later, the server opens a console again.
- **No console on a double click.** `cmake/server_window.manifest` asks Windows for it,
  so the server is still a console program for terminals and scripts.
  `prepareConsole` opens a console for `--no-gui`.
- **Shutdown order.** `CanaryServer::shutdown()` stops the dispatcher and the
  thread pool first. Then `ServerGui` stops and joins the window thread and closes
  the buffer, which disables the sink. The sink stays in the spdlog list because
  that list cannot be changed safely while other threads log.
- **A layout only arranges, and a theme only colors.** The log, the players, the buttons
  and the dialogs exist once. `drawPanels` and `drawSidebar` place them, and `theme.cpp`
  has the colors of each theme.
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
`share/imgui/copyright` inside the triplet directory. The Windows packages of
the releases have it as `LICENSE-imgui.txt`.
