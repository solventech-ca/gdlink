# Gates

Gates combine the states of the Listeners wired into them and decide whether their Executors run.

| Gate | Fires when |
| --- | --- |
| `and_gate` | every input is on |
| `or_gate` | at least one input is on |
| `xor_gate` | exactly one input is on |
| `nand_gate` | at least one input is off |
| `nor_gate` | no input is on |
| `state_gate` | the runtime is in one of the gate's selected States |
| `gdscript_gate` | a function in a project GDScript file (`res://**.gd` only, see `core/path_policy.h`) returns true |

Each gate is a `LogicBrick` subclass with a `GDLINK_BRICK_SCHEMA` block, an `evaluate(input_states)` and an
`_on_tick()` that stores the result as the gate's state.

GDLink 2.0 has no expression or inline-code gate: text in a graph never runs as code, so a shared or pasted graph
can only use scripts that are already in the project.
