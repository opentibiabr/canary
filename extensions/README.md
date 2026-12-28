# Extensions

> **Experimental.** Extensions are a proof of concept and not a stable API:
> events and signatures can change between versions, and an extension then has
> to be adapted and rebuilt.

An extension is a folder under `extensions/` that is compiled into the server
when CMake is configured with `-DFEATURE_EXTENSIONS=ON` (presets
`linux-release-extensions`, `windows-release-extensions`). The option is OFF by
default; with it OFF this folder is ignored. Extensions build through the CMake
presets only: the Visual Studio solution in `vcproj/` does not define
`FEATURE_EXTENSIONS` and does not list extension sources.

```
extensions/
  ext-example/
    src/*.cpp              compiled into the server (required)
    data/scripts/lib/*.lua libraries, loaded before the extension's other scripts (optional)
    data/scripts/<kind>/**.lua  revscripts in subfolders (talkactions/, actions/, ...), loaded after the datapack scripts (optional)
    extension.cmake           extra build settings for this extension (optional)
    README.md
```

Every folder that has a `src/` directory is an extension and is compiled in,
unless it is named in the CMake variable `EXTENSIONS_DISABLED` (semicolon
separated). The default is `ext-example`, so the example and its player command
`!extexample` do not reach a production server. Setting the variable replaces the
default: `-DEXTENSIONS_DISABLED=` compiles everything,
`"-DEXTENSIONS_DISABLED=ext-example;ext-other"` leaves out two.

The folder name is the extension's name, and it must define one entry point:

```cpp
#include "extensions/extensions.hpp"

void AddExtension_ext_example(ExtensionContext &context) { // '-' in the folder name becomes '_'
	context.onStartup([] { /* ... */ });
}
```

Two folders whose names differ only by `-` and `_` (`mod-a`, `mod_a`) would
share one entry point; CMake stops at configure time and names both.

As in the core, a script whose folder is named `events` is not loaded as a
revscript; put event callbacks in any other folder.

CMake generates `ExtensionsLoader.cpp` in the build folder, which calls every
entry point at startup in alphabetical order of the folder names. There are no
static initialisers.

To add an extension: create the folder, add `src/<something>.cpp` with the entry
point, and build again: the folder list is globbed with `CONFIGURE_DEPENDS`, so
the build re-runs CMake by itself. The configure log prints
`Extensions: <names>` and the names that were left out.

Extension scripts are loaded from `extensions/<name>/data/scripts` relative to the
server's working directory, so a deployment must ship the `extensions/` folder
next to `config.lua`.

The full contract (lifecycle, events, cost classes, reload behaviour) is in
[docs/systems/extensions/system-contract.md](../docs/systems/extensions/system-contract.md).
