# Native modules

A native module is a folder under `modules/` that is compiled into the server
when CMake is configured with `-DFEATURE_MODULES=ON` (presets
`linux-release-modules`, `windows-release-modules`). The option is OFF by
default; with it OFF this folder is ignored. Modules build through the CMake
presets only: the Visual Studio solution in `vcproj/` does not define
`FEATURE_MODULES` and does not list module sources.

```
modules/
  mod-example/
    src/*.cpp              compiled into the server (required)
    data/scripts/lib/*.lua libraries, loaded before the module's other scripts (optional)
    data/scripts/**.lua    revscripts loaded after the datapack scripts (optional)
    module.cmake           extra build settings for this module (optional)
    README.md
```

Every folder that has a `src/` directory is a module. Its folder name is its
name, and it must define one entry point:

```cpp
#include "modules_native/native_modules.hpp"

void AddModule_mod_example(ModuleContext &context) { // '-' in the folder name becomes '_'
	context.onStartup([] { /* ... */ });
}
```

Two folders whose names differ only by `-` and `_` (`mod-a`, `mod_a`) would
share one entry point; CMake stops at configure time and names both.

As in the core, a script whose folder is named `events` is not loaded as a
revscript; put event callbacks in any other folder.

CMake generates `ModulesLoader.cpp` in the build folder, which calls every
entry point at startup in alphabetical order of the folder names. There are no
static initialisers.

To add a module: create the folder, add `src/<something>.cpp` with the entry
point, and build again: the folder list is globbed with `CONFIGURE_DEPENDS`, so
the build re-runs CMake by itself. The configure log prints
`Native modules: <names>`.

Module scripts are loaded from `modules/<name>/data/scripts` relative to the
server's working directory, so a deployment must ship the `modules/` folder
next to `config.lua`.

The full contract (lifecycle, events, cost classes, reload behaviour) is in
[docs/systems/native-modules/system-contract.md](../docs/systems/native-modules/system-contract.md).
