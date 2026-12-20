# Executors

Executors are the bricks that act: move a node, play a sound, change a variable, load a scene. Each one is a
`LogicBrick` subclass in its own `<name>_executor.cpp` / `.h` pair.

## Anatomy of an executor

- **Schema.** `GDLINK_BRICK_SCHEMA(MyExecutor) { ... }` at the top of the `.cpp` declares the brick's id, menu, icon,
  hosts and every property (default, label, tooltip, when it is visible). The editor builds the brick's UI from it;
  see `core/brick_schema.h`.
- **Execution.** `execute(Node* runtime_node)` runs when the brick's Gate fires; `execute_action` forwards to it.
  Read properties with `get_properties()` and treat every value as untrusted: a saved scene can hold a missing key or
  a value of the wrong type, so fall back to the schema default.
- **Registration.** Add the class to `register_types.cpp` and the `.cpp` to `SConstruct`.

A complete walk-through, from the two files to a running scene: [Add your first brick](https://gdlink.solventech.ca/guide/developers/adding-a-brick.html).

## Shared helpers

- `LogicBrick::verbose_log(runtime, label, message)` - a brick's Verbose output (console and in-game Visual Debug).
  Log only when the brick's `verbose` property is on.
- `LogicBrick::warn_once(node, key, message)` - a setup problem the user should fix, once per node, editor and debug
  exports only.
- `NodeLookup::find_scene_first` / `find_host_first` (`core/node_lookup.h`) - turn a node name or path typed in a
  field into a node.
