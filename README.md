# GDLink

**Visual logic for Godot 4.** Build gameplay by connecting logic bricks instead of writing scripts: **listeners** notice something (a key, a collision, a timer), **gates** decide whether to go on (AND, OR, a state), and **executors** make it happen (move, play a sound, change a variable). The graph is edited inside the Godot editor and runs on a native C++ runtime.

![A GDLink graph in the Godot editor: Keyboard (Space, On Press) -> AND -> Motion2D (Character, jump)](docs/images/gdlink-jump-graph.png)

*Press Space to jump: a Keyboard listener, an AND gate and a Motion2D executor. That is the whole "script".*

GDLink is free and open source under the [MIT licence](LICENSE): no editions, keys or activation.

- **User guide:** https://gdlink.solventech.ca/guide/
- **Developer guide** (architecture, runtime, writing bricks): https://gdlink.solventech.ca/guide/developers/
- **Questions and help:** [Discord](https://discord.gg/e4Dn9DcKwr)
- **Made by** [Solven Technology Inc.](https://solventech.ca) · contact: solventechca@gmail.com

---

## Use GDLink in your game

1. Download the release zip for your platform from [Releases](../../releases).
2. Unzip it into your Godot project, so you have `res://addons/gdlink/`.
3. In Godot: **Project → Project Settings → Plugins**, enable **GDLink**.
4. Select a node and open the **GDLink** panel at the bottom of the editor.
5. Check it works: add a **Keyboard** listener (Key: Space, Trigger: On Press), an **AND** gate and a **PRINT**
   executor, connect them left to right, save the scene and press **F6**. Click the game window and press Space:
   each press prints a line in Godot's Output. The guide walks through it:
   [Build your first graph](https://gdlink.solventech.ca/guide/getting-started/gdlink-toolset.html).

The zip also has a `LICENSE.txt` next to `addons/`. It is a copy of GDLink's licence; you don't need to keep it in your project.

GDLink needs **Godot 4.7 or newer**. Release zips are provided for Windows and Linux; each also carries the web
libraries, so a game can be exported to the web from either editor (Godot's own web export templates are all you need).

---

## Build GDLink from source

These steps take a fresh machine to a running GDLink you can change. Commands are shown for Windows (PowerShell) and Linux (bash).

### 1. Install the tools

| Tool | Version | Notes |
|---|---|---|
| [Godot](https://godotengine.org/download/archive/) | **4.7.2-stable** | On Windows, also download the console build (`*_console.exe`) for command-line use |
| [Git](https://git-scm.com/) | any recent | |
| [Python](https://www.python.org/) | 3.11 or newer | |
| [SCons](https://scons.org/) | 4.x | `python -m pip install scons` |
| C++ compiler | Windows: Visual Studio 2022 Build Tools ("Desktop development with C++"). Linux: GCC 11+ or Clang 14+ | |

### 2. Get the source and godot-cpp

GDLink is built against **godot-cpp 10.0.0-stable**. Clone both side by side:

```bash
git clone https://github.com/solventech-ca/gdlink.git
git clone --branch 10.0.0-stable https://github.com/godotengine/godot-cpp.git
```

Tell the build where godot-cpp is:

```powershell
# Windows (PowerShell)
$env:GODOT_CPP_PATH = "$PWD\godot-cpp"
```

```bash
# Linux
export GODOT_CPP_PATH="$PWD/godot-cpp"
```

(You can also pass it to SCons as `godot_cpp=<path>`.)

### 3. Build the native library

```bash
cd gdlink/src
scons platform=windows target=template_debug      # Windows, for the editor
scons platform=linux   target=template_debug      # Linux, for the editor
```

The first build also compiles godot-cpp and takes several minutes; later builds only recompile what changed. Add `target=template_release` for the optimised library that ships in releases.

The library is written to `gdlink/bin/<platform>/<target>/`. Copy it into the addon:

| You built | Copy to |
|---|---|
| `bin/windows/template_debug/gdlink.dll` | `addons/gdlink/bin/gdlink_win64_debug.dll` |
| `bin/windows/template_release/gdlink.dll` | `addons/gdlink/bin/gdlink_win64_release.dll` |
| `bin/linux/template_debug/libgdlink.so` or `template_release/libgdlink.so` | `addons/gdlink/bin/linux/template_release/libgdlink.so` |
| `bin/web/template_release/gdlink.wasm` (see below) | `addons/gdlink/bin/web/threads/` or `.../nothreads/` |

On Linux the editor and exported games use the same library file, so whichever build you made goes in
`linux/template_release/`.

```powershell
# Windows, from the gdlink folder
New-Item -ItemType Directory -Force addons\gdlink\bin | Out-Null
Copy-Item bin\windows\template_debug\gdlink.dll addons\gdlink\bin\gdlink_win64_debug.dll
```

```bash
# Linux, from the gdlink folder
mkdir -p addons/gdlink/bin/linux/template_release
cp bin/linux/template_debug/libgdlink.so addons/gdlink/bin/linux/template_release/libgdlink.so
```

**Web (optional).** Web export needs the GDLink library built with **Emscripten 4.0.20**, the version Godot 4.7.2's
web templates are built with. Build it against a *separate* godot-cpp clone: godot-cpp writes its generated bindings
into its own folder for one pointer size, and a 32-bit web build there breaks the next 64-bit desktop build.

```bash
# with Emscripten 4.0.20 active (emsdk activate 4.0.20) and GODOT_CPP_PATH pointing at the separate clone
scons platform=web target=template_release threads=yes   # copy to addons/gdlink/bin/web/threads/gdlink.wasm
scons platform=web target=template_release threads=no    # copy to addons/gdlink/bin/web/nothreads/gdlink.wasm
```

Godot picks the library by the export's **Thread Support** setting.

### 4. Open it in Godot

The repository is itself a Godot project. Import `gdlink/project.godot` in Godot 4.7.2 after building the native library. The GDLink plugin is already enabled. Press **F5**, hold **D** to move the block, then press **R** to reset. Open any of the [six starter lessons](examples/README.md) and press **F6** to run that scene.

### 5. Check that it loads cleanly

From the `gdlink` folder (on Windows use the console build of Godot):

```bash
godot --headless --path . --import
godot --headless --editor --path . --quit-after 300
```

The output must contain `GDLink v2.0…` and **no** `ERROR` or `SCRIPT ERROR` lines. Run this after every change.

### 6. Run the unit tests

The tests use [GUT](https://github.com/bitwes/Gut) 9.5.0 (MIT), which is not part of this repository. Copy its
`addons/gut` folder into `addons/gut` (the folder is ignored by git), then:

```bash
godot --headless --path . --import
godot --headless --path . -s addons/gut/gut_cmdln.gd -gdir=res://tests/unit -gprefix=test_ -gsuffix=.gd -gexit
```

Every test must pass. Pull requests run the same tests on Windows and Linux.

---

## Make a change

| You want to… | Start here |
|---|---|
| Understand how it fits together | [Developer guide → Architecture](https://gdlink.solventech.ca/guide/developers/architecture.html) |
| Fix or change a brick's behaviour | `src/listeners/`, `src/gates/`, `src/executors/`; rebuild (step 3) |
| Change a brick's fields in the editor | the schema in the brick's own source file under `src/`; rebuild (step 3) |
| Add a new brick | [Developer guide → Adding a brick](https://gdlink.solventech.ca/guide/developers/adding-a-brick.html) |
| Change the editor | `addons/gdlink/editor/` (GDScript) |

Ground rules:

- **The runtime is C++.** Everything that runs in a game lives in `src/`; the GDScript under `addons/gdlink/` is the editor.
- **No network calls**, no files outside `res://` (read) and `user://` (write), no running other programs.
  Resources a brick loads by path go through `GDLinkPathPolicy::load_resource` (project files only).
- **Text never becomes an object.** Parse values with `ValueParse` (`src/core/value_parse.h`), never `str_to_var`:
  save files and variables can hold text a player wrote.
- **Keep saved graphs working.** Graphs saved by GDLink 2.0 or later must still load and run.
- **One topic per pull request**, small enough to review in one sitting.

## Repository layout

```text
gdlink/
├── project.godot          opens the repository as a Godot project
├── addons/gdlink/         the addon: what users install
│   ├── plugin.gd          editor plugin entry point
│   ├── editor/            the GDLink panel, brick configs, catalogue, persistence
│   └── bin/               native libraries (built locally, shipped in releases)
├── src/                   the native runtime (C++, GDExtension)
│   ├── SConstruct         build script
│   ├── core/              LogicBrick, LogicBrickManager, metadata helpers
│   ├── listeners/  gates/  executors/
├── examples/              example scenes built only from bricks
├── tests/unit/            unit tests (GUT), run on every pull request
├── LICENSE                MIT
├── CONTRIBUTING.md        how to contribute
├── CHANGELOG.md           what changed in each release
├── docs/DESIGN.md         how GDLink works, and the known debt
└── SECURITY.md            how to report a security problem
```

## Contributing

Pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first. Every pull request is built on Windows and Linux, runs the unit tests and the GDScript lint, and is reviewed by a maintainer; Solven also runs its demo scenes and release checks before merging. Sign off your commits (`git commit -s`) to confirm you wrote the change and can contribute it under the MIT licence.

**Security problems:** please do not open a public issue. See [SECURITY.md](SECURITY.md).

## How GDLink is made

GDLink is built by a two-person studio. We decide what GDLink does and how it works: the brick design, the
architecture, what goes in and what stays out. Much of the code is written with AI coding assistants working under
our direction. We review the changes and test them before they land, and we stay responsible for all of it.

What that means for you:

- **GDLink does not use AI.** There are no AI features, models or network calls in the addon or in your exported
  game. You build with bricks in the Godot editor; nothing needs an AI account or tool.
- **Your graphs are yours.** A GDLink graph is plain data saved in your scene. It runs on GDLink's C++ runtime and
  stays readable and editable by hand.
- **Changes are tested.** Every pull request is built on Windows and Linux and runs the unit tests in `tests/`; the
  editor, the brick catalogue and the example scenes are loaded in Godot. Before a release we also run our demo
  scenes and the games we build with GDLink.

AI helped us build a tool we wanted for years, faster than two people could have alone. GDLink itself is for
making games by hand, and we keep it that way.

## Licence and name

GDLink's code is released under the [MIT licence](LICENSE), copyright Solven Technology Inc. The name **GDLink** and its logo are trademarks of Solven Technology Inc.: you may use, change and redistribute the code, but a modified or forked version must use a different name. See [TRADEMARK.md](TRADEMARK.md).

Godot is a trademark of the Godot Foundation. GDLink is not affiliated with or endorsed by the Godot Foundation.
