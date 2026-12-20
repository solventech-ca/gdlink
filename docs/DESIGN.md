# How GDLink works, and what is still rough

Notes for contributors: how the parts fit together, why they are shaped this way, and the known debt we would rather
you hear from us than discover. Read [CONTRIBUTING.md](../CONTRIBUTING.md) first for how to build and check a change.

## The parts

| Part | Language | Where | Job |
|---|---|---|---|
| Runtime | C++ (GDExtension) | `src/core`, `src/listeners`, `src/gates`, `src/executors` | Loads a graph, runs it every frame in the editor's Play and in exported games |
| Brick registry | C++ | `src/core/brick_registry.*`, `brick_schema.h` | One schema per brick: id, category, menu, allowed hosts, every property with its default and options |
| Editor | GDScript | `addons/gdlink/editor` | The Logic Bricks panel: GraphEdit view, menus, property controls, variables, states, presets, debugger |
| Graph model | C++ | `src/core/graph.*`, `editor_graph.*`, `editor_metadata.*` | The saved format, its validation, and the records the editor reads and writes |

The editor never decides what a brick is. Menus, property controls and host rules all come from the registry, so a
brick added in C++ appears in the editor with no GDScript change.

## A graph

A graph is plain data in the scene, in the `logic_bricks_data` metadata of the node it controls (the **host**: a
Node2D, Node3D or Control). The host gets a `GDLinkRuntime` child, which runs the graph.

```text
{"format": "gdlink.graph", "version": 2,
 "bricks": [{"id", "type", "enabled", "state_mask", "props", "editor": {title, position, size}}],
 "connections": [{"from", "to", "to_port"}], "states": {...}}
```

- `props` keeps only values that differ from the brick's default, so a graph stays readable and small.
- There are exactly two kinds of connection: **listener → gate** and **gate → executor**. The loader drops any other
  connection with a warning, as the editor does, so a hand-edited file cannot make a graph that behaves differently
  once it is opened in the editor.
- Text in a graph is never run as code (see [SECURITY.md](../SECURITY.md)).

## A frame

1. The scheduler ticks every `GDLinkRuntime` that has work.
2. Each runtime asks its listeners for their state, evaluates its gates (a virtual `evaluate` per gate), and runs the
   executors whose gate is true, in graph order.
3. Only bricks active in the current state mask run. States are bit layers, so one brick can be live in several.

Per-frame cost matters because every listener runs every frame:

- A brick's properties are parsed into a typed config once and again only when a property changes
  (`BrickConfigCache`, `brick_config.h`), not read from a Dictionary each frame.
- Variable bindings (a property driven by a variable) are resolved into a plan once per brick and reused.
- Bricks that do no per-frame work are detected when they are registered and are not ticked.

## Variables, messages, states

- **Local variables** live on the host; **global variables** live in an autoload (`GDLinkGlobals`) and in Project
  Settings, so they survive scene changes.
- Any number property can be **bound** to a variable (the V/L button beside a field); vector fields can bind each
  axis.
- **Messages** are sent by name; every Message listener for that name receives them.
- A **global brick** is one chain that runs in several states: the editor keeps one linked copy per state so every
  wire stays inside its lane, and the runtime joins the copies back into one brick.

## Why some things are the way they are

- **The editor is GDScript, the runtime is C++.** Godot's GraphEdit is editor UI and stays in GDScript; everything that
  runs in a game is native, so a game pays no GDScript cost for its logic.
- **The editor validates, and so does the loader.** Graphs are text in a scene, so anything can write one. The loader
  re-checks connection kinds, property values and whether each brick suits its host, instead of trusting the editor.
- **Paths are project files only.** A brick that loads a scene, sound or texture accepts `res://` paths, even when the
  path comes from a variable.

## Known debt

These are real, known and planned; a pull request on any of them is welcome.

- **Editor dependencies.** `editor_setup.gd` wires the panel, `editor_selection_controller.gd` switches graphs
  and `editor_dialogs.gd` handles prompts. These helpers still access the host's fields directly.
  `graph/graph_edit_commands.gd` coordinates edits and delegates saved variable references to `variables/scene_variable_renames.gd`.
  When narrowing these interfaces, check shortcuts, per-node undo, scene saves and reopening together.
- **Typed configs cover the per-frame executors only** (Motion, Transform, Path, Mouse). About 60 other executors
  still read their properties from a Dictionary when they run. Correct, but slower than it needs to be.
- **2D and 3D share a core for Motion, Transform and Path only.** Other 2D/3D brick pairs still repeat logic with
  swapped types.
- **Size limits.** The GDScript lint check reports file length, return count and public method count as warnings.
  Review these separately from lint errors. A short branch per supported property type can be easier to read
  than one long conditional expression.
- **The public unit tests are a subset.** The tests in `tests/unit` cover the public bricks, the editor storage, the
  scheduler, states and the security promises. Demo-scene runs are not public yet.
- **macOS is not supported yet.** Windows, Linux and the web are.
