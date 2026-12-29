# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

VibeTTD is a fork of [OpenTTD](https://github.com/OpenTTD/OpenTTD), a C++20 transport simulation game. `master` mirrors upstream; changes go on `develop` or on feature branches.

Upstream does not accept issues or pull requests written by AI tools (see "Use of AI" in `CONTRIBUTING.md`), so never open either against OpenTTD/OpenTTD.

Every new feature must be added to the "What's different from OpenTTD" section at the top of `README.md`, in the same branch as the feature. Leave the original OpenTTD README below it unchanged, to avoid merge conflicts.

## Commands

In-source builds are rejected; use `build/` (git-ignored). The default build type is Debug with asserts.

```sh
cmake -S . -B build                                      # configure; add -DCMAKE_BUILD_TYPE=RelWithDebInfo for a much faster game
cmake --build build -j 8                                 # build everything
cmake --build build -j 8 --target openttd                # game only (also: openttd_test, strgen, settingsgen)
cd build && ./openttd                                    # run from the build folder, which holds lang/, baseset/, ai/ and game/
```

Tests are Catch2 unit tests (`src/tests/`) and script regressions (`regression/`). `ctest` does not rebuild, so build first.

```sh
cd build
ctest -j 8 --timeout 120 --output-on-failure             # everything, as CI does
./openttd_test "Utf8View - iterate"                      # one unit test by name; wildcards work: "Utf8View*"
ctest -R '^regression_gs$' --output-on-failure           # one regression: regression_{regression,stationlist,gs,gs_compat}
cmake --build . --target regression_gs                   # same, but rebuilds what it needs first
```

A regression runs `main.nut` in a headless game and compares the output with `result.txt` in the same folder. On failure the actual output is written to `build/regression_<name>_output.txt`. When a change in output is intended, update `result.txt`.

CI also runs these checks, which work locally from the repository root:

```sh
python3 .github/unused-strings.py                        # STR_ entries in english.txt that nothing uses
python3 .github/file-descriptions.py                     # every source file needs a valid @file comment
python3 .github/script-missing-mode-enforcement.py       # script API functions lacking company/deity mode checks
```

## Architecture

### Determinism and commands

Multiplayer is lockstep: a joining client gets a savegame, then only receives commands, and every client simulates the rest itself. Game state must therefore evolve identically everywhere, or clients desync. This constrains most code changes:

- Game state may only change inside the game loop (`StateGameLoop()` in `openttd.cpp`) or in a command. GUI code and scripts must go through commands.
- Use `Random()` only in game state code, and `InteractiveRandom()` for GUI, sound and other local effects. `Random()` state is the checksum used to detect desyncs.
- Sorting must have no ties that depend on platform or order, and cached values must be invalidated properly. `-d desync=2` revalidates caches every tick; see `docs/desync.md`.
- Anything that influences the simulation must be saved in the savegame.

A command is a `Cmd...(DoCommandFlags flags, ...)` function in a `*_cmd.cpp`, returning `CommandCost` or a tuple starting with it. It is called once to test and again to execute, and may only modify state when `flags` has `DoCommandFlag::Execute`. To add one:

1. Add it to `enum class Commands` in `command_type.h`.
2. Declare it and add `DEF_CMD_TRAIT` in the matching `*_cmd.h`. A new header must also be included in `command.cpp` and `network/network_command.cpp`, where the dispatch tables are generated from the traits.
3. If it has a GUI callback (`Cc...`), register that in `_callback_tuple` in `network/network_command.cpp`.

Players' actions use `Command<Commands::X>::Post(...)`, which handles networking and errors. `Command<Commands::X>::Do(flags, ...)` is only for calls from the game loop or from inside another command.

### Game state

- **Map:** an array of tiles whose data is packed into the fields `type`, `height` and `m1`-`m8`. Use the accessors in the `*_map.h` files rather than the raw fields. The meaning of every bit is documented in `docs/landscape.html` and `docs/landscape_grid.html`, which must be updated when it changes. Behaviour per `TileType` is dispatched through `TileTypeProcs` (`tile_cmd.h`).
- **Underground:** VibeTTD has a second layer of tiles below the map, in the same array (`map_func.h`). `Map::Size()`, `Map::SizeY()` and `Map::Iterate()` only cover the surface. Use `SurfaceTile()`, `UndergroundTile()` and `TileSurfaceY()` to convert, and `Map::IterateAll()` for loops that must see everything. Commands refuse underground tiles unless they have `CommandFlag::Underground`. The `xy` and `spread` of stations are always on the surface. A viewport shows one of the two layers (`Viewport::underground`), and scrolling to a tile switches to its layer.
- **Pools:** vehicles, towns, stations, companies, etc. live in `Pool`s (`core/pool_type.hpp`) and are referred to by typed IDs. Use `Town::Get(id)`, `Town::GetIfValid(id)` and `for (Town *t : Town::Iterate())`. Vehicle types derive from `SpecializedVehicle`, stations and waypoints from `SpecializedStation`.
- **Timers** (`src/timer/`): `TimerGameCalendar` (dates, vehicle introduction) and `TimerGameEconomy` (production, finances) are separate clocks. `TimerGameTick` counts ticks. `TimerGameRealtime` and `TimerWindow` are not deterministic and are only for things outside the game state.

### Savegames

Every older savegame must stay loadable, and so must savegames from OpenTTD, including versions newer than the fork point once they are merged in. `src/saveload/*_sl.cpp` describes what is stored per chunk, with fields conditional on a `SaveLoadVersion` (`saveload/saveload.h`). Conversions of old data are in `saveload/afterload.cpp`.

Do not add VibeTTD's own entries to `SaveLoadVersion`: upstream will use the same numbers for something else, after which OpenTTD savegames are misread. Data that OpenTTD does not know belongs to a feature in `saveload/vibettd_sl.cpp`, which has its own version number. A savegame is only marked as a VibeTTD savegame, and only contains the data of a feature, when the game uses that feature; all other savegames must stay loadable by OpenTTD. See "Savegames of VibeTTD" in `docs/savegame_format.md`.

### Settings

Settings are defined in `src/table/settings/*.ini`, which `settingsgen` turns into `table/settings.h`; the variables themselves are in `settings_type.h`. `_settings_client` is local to the player. `_settings_game` belongs to the running game; it is saved, synchronised and changed by command, except for settings flagged `NoNetworkSync` or `NotInSave`. `_settings_newgame` is the template for new games; `GetGameSettings()` picks the right one of the two.

### GUI

Windows are `Window` subclasses in `*_gui.cpp`. Each has a nested widget tree of `NWidgetPart`s, a `WindowDesc`, and widget IDs in `src/widgets/*_widget.h`. Game code does not call windows directly: it uses `SetWindowDirty()` to redraw or `InvalidateWindowData()` to trigger `OnInvalidateData()`. Some of the widget enums are exported to game scripts through `script/api/script_window.hpp.in`.

### Strings

All visible text is in `src/lang/english.txt`, which `strgen` compiles to `STR_...` IDs in `table/strings.h`. Do not edit the other languages; an external translation tool manages them, and compile warnings about them can be ignored. If the meaning of a string changes, give it a new ID instead of reusing the old one. See `docs/eints.md`.

### NewGRF

NewGRFs are add-ons that change graphics and behaviour. `src/newgrf/` parses the files, with one source file per action. `src/newgrf_*.cpp` evaluates the loaded data at run time, per feature, through `ResolverObject` (`newgrf_spritegroup.h`).

### AI and game scripts

Both run Squirrel scripts (`src/script/`, with `src/ai/` and `src/game/` on top) and share the API in `src/script/api/script_*.hpp`. The bindings are generated from those headers, and the `@api` doc tags decide what AIs and game scripts can see. API functions check their input with `EnforcePrecondition` and change the game with `ScriptObject::Command<...>::Do`. When the API changes, update `ai_changelog.hpp` and `game_changelog.hpp`, and for breaking changes also the compatibility scripts `bin/ai/compat_*.nut` and `bin/game/compat_*.nut`.

### Drivers

Video, sound and music backends and blitters are chosen at run time. Null drivers allow running headless: `-v null -s null -m null`, or `-D` for a dedicated server.

## Conventions

`CODINGSTYLE.md` has the full rules. The ones that are easiest to miss:

- New source files must be added to `add_files()` (tests: `add_test_files()`) in the `CMakeLists.txt` of their folder. File names must be unique across the whole source tree.
- `.cpp` files include `stdafx.h` first and `safeguards.h` last. The latter makes C functions such as `malloc`, `strdup` and `snprintf` compile errors.
- Everything gets Doxygen comments, including parameters, return values and enum values. Every file starts with the licence header and a `@file` comment.
- Indent with tabs, write `Type *name`, access members through `this->`, and prefix globals with `_`. Function braces go on their own line; a single-statement `if` without `else` goes on one line.
- Comments on their own line use `/* */`; `//` is only for the end of a code line.
- Do not realign neighbouring lines just to fit a new comment.

Commit messages follow `<Keyword>( #<issue>|<commit>)?: ([Component])? <Details>`, starting with a capital and without a final dot:

- Noticeable to players: `Feature`, `Add`, `Change`, `Fix`, `Remove`, `Revert`, `Doc`. Describe what the player notices, not the code. Add `[NewGRF]` or `[Script]` for changes aimed at add-on authors.
- Internal only: `Codechange`, `Cleanup`, `Codefix`.
- Examples: `Fix #5926: [YAPF] Infinite loop in pathfinder`, `Codefix 80dffae: Warning about unsigned unary minus`.
