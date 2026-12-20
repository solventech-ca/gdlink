# Listeners

Listeners are the bricks that sense: a key press, a collision, a timer, a variable reaching a value. Each one is a
`LogicBrick` subclass in its own `<name>_listener.cpp` / `.h` pair.

## Anatomy of a listener

- **Schema.** `GDLINK_BRICK_SCHEMA(MyListener) { ... }` at the top of the `.cpp` declares the brick and its properties;
  see `core/brick_schema.h`.
- **Evaluation.** `evaluate()` returns whether the listener is triggered this tick (trigger modes such as on press,
  while held and on release live here); `_on_tick()` applies Invert and stores the result as the brick's state,
  which its Gates read.
- **Registration.** Add the class to `register_types.cpp` and the `.cpp` to `SConstruct`.

Verbose output goes through `LogicBrick::verbose_log`, and only while the brick's `verbose` property is on.
