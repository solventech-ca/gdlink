extends GutTest
const PerfBudget = preload("res://tests/perf/perf_budget.gd")

## What one GDLink logic tick costs, measured on real native runtimes.
##
## A game pays a fixed cost per runtime every tick (inbox swap, input refresh, motion resolve, debug forward) plus a cost
## per brick in the native pipeline. A busy 2D wave level starts 50-95 runtimes; at the costs measured on 2026-12-12
## (about 25 us per runtime and 8 us per brick) GDLink alone took 5-13 ms of each 16.7 ms frame natively and more than a
## whole frame on the web. These budgets keep both costs down. Timings are medians of several runs so one slow run on a
## busy machine does not fail the test.

const RUNTIMES := 60
const TICKS := 60
const RUNS := 7

## Per runtime, per tick, for a 3-brick graph (always -> and -> Set State 0, a no-op). Most of a game's runtimes are this
## small: health-bar anchors, ladder exits, pickups. Debug build: about 21 us before the 2026-12-12 tick work (every
## runtime variable read by name), about 8 us after.
const SMALL_RUNTIME_BUDGET_USEC := 12.0
## Per extra brick, per tick (a chain of and gates feeding the same executor). About 0.4 us before (the FPS-look
## pre-init scanned every brick of the graph every tick), about 0 after (the list is kept per graph).
const PER_BRICK_BUDGET_USEC := 0.2

var _hosts: Array[Node] = []

func after_each() -> void:
	for h in _hosts:
		if is_instance_valid(h):
			h.free()
	_hosts.clear()

func _brick(id: String, type: String, props := {}) -> Dictionary:
	return {"id": id, "type": type, "enabled": true, "state_mask": 1, "props": props}

## always -> and_1 -> ... -> and_n -> Set State 0.
func _chain_graph(gates: int) -> Dictionary:
	var bricks := [_brick("on", "always")]
	var edges := []
	var prev := "on"
	for i in gates:
		var id := "g%d" % i
		bricks.append(_brick(id, "and"))
		edges.append({"from": prev, "to": id, "to_port": 0})
		prev = id
	bricks.append(_brick("keep", "state_executor", {"mode": "Set State", "state_index": 0}))
	edges.append({"from": prev, "to": "keep", "to_port": 0})
	return {"format": "gdlink.graph", "version": 2, "bricks": bricks, "connections": edges, "states": {"names": {}}}

func _make_runtimes(count: int, graph: Dictionary, host_class := "Node2D") -> Array:
	var runtimes := []
	for i in count:
		var host: Node = ClassDB.instantiate(host_class)
		host.name = "Host%d" % i
		host.set_meta("logic_bricks_data", graph)
		host.set_meta("local_variables", {"hp": 5, "facing_left": true})
		add_child(host)
		_hosts.append(host)
		var rt = ClassDB.instantiate("GDLinkRuntime")
		host.add_child(rt)
		runtimes.append(rt)
	return runtimes

## Median microseconds per runtime per tick, ticked by the shared scheduler as in a game.
func _usec_per_runtime_tick(runtimes: Array) -> float:
	var scheduler = GDLinkScheduler.get_instance()
	assert_not_null(scheduler, "the runtimes are ticked by the shared scheduler")
	if scheduler == null:
		return INF
	var count := int(scheduler.get_stats().runtimes)
	assert_eq(count, runtimes.size(), "only this test's runtimes are registered")
	for w in 30:  # warm-up: first ticks build caches and settle the CPU clock
		scheduler.tick_now(1.0 / 60.0)
	var samples: Array[float] = []
	for r in RUNS:
		var t0 := Time.get_ticks_usec()
		for t in TICKS:
			scheduler.tick_now(1.0 / 60.0)
		samples.append(float(Time.get_ticks_usec() - t0) / (TICKS * count))
	samples.sort()
	return samples[RUNS / 2]

func _clear() -> void:
	after_each()
	await get_tree().process_frame

func test_small_runtime_tick_stays_within_budget() -> void:
	var runtimes := _make_runtimes(RUNTIMES, _chain_graph(1))
	assert_true(bool(runtimes[0].is_running), "the runtimes run")
	var cost := _usec_per_runtime_tick(runtimes)
	gut.p("[TICK COST] 3-brick runtime: %.2f us per tick (budget %.1f)" % [cost, SMALL_RUNTIME_BUDGET_USEC])
	PerfBudget.within(self, cost, SMALL_RUNTIME_BUDGET_USEC, "fixed cost of one small runtime per tick (us)")

func test_per_brick_tick_cost_stays_within_budget() -> void:
	var small := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _chain_graph(1)))
	await _clear()
	var big := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _chain_graph(41)))
	var per_brick := (big - small) / 40.0
	gut.p("[TICK COST] 43-brick runtime: %.2f us, 3-brick %.2f us -> %.3f us per brick (budget %.1f)" % [big, small, per_brick, PER_BRICK_BUDGET_USEC])
	PerfBudget.within(self, per_brick, PER_BRICK_BUDGET_USEC, "cost per extra brick per tick (us)")

## always + `count` listeners of one kind -> one or gate -> Set State 0.
func _listener_graph(type: String, props: Dictionary, count: int) -> Dictionary:
	var bricks := [_brick("on", "always"), _brick("g", "or"), _brick("keep", "state_executor", {"mode": "Set State", "state_index": 0})]
	var edges := [{"from": "on", "to": "g", "to_port": 0}, {"from": "g", "to": "keep", "to_port": 0}]
	for i in count:
		bricks.append(_brick("l%d" % i, type, props))
		edges.append({"from": "l%d" % i, "to": "g", "to_port": 0})
	return {"format": "gdlink.graph", "version": 2, "bricks": bricks, "connections": edges, "states": {"names": {}}}

## Per listener per tick: (runtimes with 20 such listeners - runtimes with none) / 20.
func _per_listener_usec(type: String, props: Dictionary, host_class := "Node2D") -> float:
	var base := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _listener_graph(type, props, 0), host_class))
	await _clear()
	var many := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _listener_graph(type, props, 20), host_class))
	await _clear()
	return (many - base) / 20.0

## The listeners a game has most of. Debug build; before/after in the test output and the commit.
const KEYBOARD_LISTENER_BUDGET_USEC := 3.0
const VARIABLE_LISTENER_BUDGET_USEC := 3.0

func test_keyboard_listener_tick_cost() -> void:
	var cost: float = await _per_listener_usec("keyboard", {"key": "D", "trigger_mode": "While Held"})
	gut.p("[TICK COST] Keyboard listener: %.2f us per tick (budget %.1f)" % [cost, KEYBOARD_LISTENER_BUDGET_USEC])
	PerfBudget.within(self, cost, KEYBOARD_LISTENER_BUDGET_USEC, "keyboard listener (us)")

func test_variable_listener_tick_cost() -> void:
	var local_cost: float = await _per_listener_usec("variable_listener", {"scope": "Local", "property_name": "hp", "comparison": "Greater", "value": "0"})
	var globals := get_node_or_null("/root/GDLinkGlobals")
	assert_not_null(globals, "the GDLinkGlobals autoload")
	var had_score: bool = globals != null and globals.has_variable("score")
	var old_score = globals.get_variable("score") if had_score else null
	if globals:
		globals.set_variable("score", 3)
	var global_cost: float = await _per_listener_usec("variable_listener", {"scope": "Global", "property_name": "score", "comparison": "Greater", "value": "0"})
	if globals and had_score:
		globals.set_variable("score", old_score)
	elif globals:
		globals.global_variables.erase("score")  # delete_variable would save project.godot
	gut.p("[TICK COST] Variable listener: Local %.2f us, Global %.2f us per tick (budget %.1f)" % [local_cost, global_cost, VARIABLE_LISTENER_BUDGET_USEC])
	PerfBudget.within(self, local_cost, VARIABLE_LISTENER_BUDGET_USEC, "Variable listener, Local (us)")
	PerfBudget.within(self, global_cost, VARIABLE_LISTENER_BUDGET_USEC, "Variable listener, Global (us)")

## always -> and -> `count` executors of one kind.
func _executor_graph(type: String, props: Dictionary, count: int) -> Dictionary:
	var bricks := [_brick("on", "always"), _brick("g", "and")]
	var edges := [{"from": "on", "to": "g", "to_port": 0}]
	for i in count:
		bricks.append(_brick("x%d" % i, type, props))
		edges.append({"from": "g", "to": "x%d" % i, "to_port": 0})
	return {"format": "gdlink.graph", "version": 2, "bricks": bricks, "connections": edges, "states": {"names": {}}}

## Per executor per tick (fired every tick): (runtimes with 20 - runtimes with 1) / 19.
func _per_executor_usec(type: String, props: Dictionary) -> float:
	var base := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _executor_graph(type, props, 1)))
	await _clear()
	var many := _usec_per_runtime_tick(_make_runtimes(RUNTIMES / 2, _executor_graph(type, props, 20)))
	await _clear()
	return (many - base) / 19.0

## A Sprite executor whose Flip H follows a Local variable (a platformer's facing), fired every tick. About 55 us before
## 2026-12-13 (bindings resolved three times a tick, from scratch), about 10 after.
const SPRITE_EXECUTOR_BUDGET_USEC := 16.0

func test_sprite_executor_with_binding_tick_cost() -> void:
	var cost: float = await _per_executor_usec("sprite", {"action": "Play Animation", "animation": "run",
		"flip_h": false, "flip_h_var_mode": true, "flip_h_var_name": "facing_left", "flip_h_var_scope": false})
	gut.p("[TICK COST] Sprite executor (Flip H bound): %.2f us per tick (budget %.1f)" % [cost, SPRITE_EXECUTOR_BUDGET_USEC])
	PerfBudget.within(self, cost, SPRITE_EXECUTOR_BUDGET_USEC, "sprite executor (us)")

## Collision listeners on an Area2D with nothing overlapping (most of a level's triggers, most of the time).
## About 2 us before 2026-12-13 (properties and the six body-type checks every tick), about 0.6 after.
const COLLISION_LISTENER_BUDGET_USEC := 1.2

func test_collision_listener_tick_cost() -> void:
	var any_cost: float = await _per_listener_usec("collision", {"collision_type": "Any"}, "Area2D")
	var group_cost: float = await _per_listener_usec("collision", {"collision_type": "Group", "target": "player"}, "Area2D")
	gut.p("[TICK COST] Collision listener (Area2D, idle): Any %.2f us, Group %.2f us per tick (budget %.1f)" % [any_cost, group_cost, COLLISION_LISTENER_BUDGET_USEC])
	PerfBudget.within(self, any_cost, COLLISION_LISTENER_BUDGET_USEC, "Collision listener, Any (us)")
	PerfBudget.within(self, group_cost, COLLISION_LISTENER_BUDGET_USEC, "Collision listener, Group (us)")
