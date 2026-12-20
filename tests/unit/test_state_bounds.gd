extends "res://addons/gut/test.gd"
## State numbers are 0..29 (threat model F4). A State index can come from a variable (a save file, the player) and
## initial_state from a scene; out-of-range values are refused instead of shifting a bit out of range (undefined
## behaviour in C++).
const _GraphStore = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")  # writes graphs in the 2.0 format


func _host(bricks: Array, conns: Array, initial_state = null) -> Array:
	var game_obj := Node2D.new()
	add_child_autofree(game_obj)
	if initial_state != null:
		game_obj.set_meta("initial_state", initial_state)
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	game_obj.set_meta("logic_bricks_data", _GraphStore.stored_from_records({"bricks": bricks, "connections": conns}))
	game_obj.set_meta("local_variables", {})
	game_obj.add_child(runtime)
	return [game_obj, runtime]


func _b(name: String, type: String, brick_type: String, props: Dictionary) -> Dictionary:
	props["state_mask"] = props.get("state_mask", 1)
	return {"name": name, "category": type, "brick_type": brick_type, "enabled": true, "properties": props}


func _set_state(index: int) -> int:
	var h = _host([_b("L1", "Listener", "Always", {}), _b("G1", "Gate", "AND", {}),
		_b("S1", "Executor", "State", {"mode": "Set State", "state_index": index})],
		[{"from_brick": "L1", "to_brick": "G1"}, {"from_brick": "G1", "to_brick": "S1"}])
	h[1]._execute_bricks()
	return int(h[1]._pending_state_mask)


func test_set_state_in_range():
	assert_eq(_set_state(29), 1 << 29, "State 29 is the last State")


func test_set_state_out_of_range_changes_nothing():
	for index in [30, 64, -1]:
		assert_eq(_set_state(index), 1, "state %d is refused; the mask stays" % index)
		assert_engine_error("state %d is not a State (0-29)" % index, "state %d is reported" % index)


func test_initial_state_out_of_range_starts_in_state_0():
	assert_eq(int(_host([], [], 64)[1].state_mask), 1, "initial_state 64 -> State 0")
	assert_eq(int(_host([], [], -3)[1].state_mask), 1, "initial_state -3 -> State 0")
	assert_eq(int(_host([], [], 2)[1].state_mask), 4, "initial_state 2 is kept")
