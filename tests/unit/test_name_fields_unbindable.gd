extends "res://addons/gut/test.gd"
## Fields that name engine code are never taken from a variable (threat model F3): a save file or the player must not
## choose which method the Group executor calls or which signal the Signal executor emits.
const _GraphStore = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")  # writes graphs in the 2.0 format

var _hits := 0


func _host(bricks: Array, conns: Array, locals: Dictionary) -> Array:
	var game_obj := Node2D.new()
	game_obj.name = "GameObject"
	add_child_autofree(game_obj)
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	game_obj.set_meta("logic_bricks_data", _GraphStore.stored_from_records({"bricks": bricks, "connections": conns}))
	game_obj.set_meta("local_variables", locals)
	game_obj.set_meta("_logic_state_mask", 1)
	game_obj.add_child(runtime)
	runtime.state_mask = 1
	return [game_obj, runtime]


func _b(name: String, type: String, brick_type: String, props: Dictionary) -> Dictionary:
	props["state_mask"] = props.get("state_mask", 1)
	return {"name": name, "category": type, "brick_type": brick_type, "enabled": true, "properties": props}


func _bound(field: String, var_name: String) -> Dictionary:
	return {field + "_var_mode": true, field + "_var_scope": false, field + "_var_name": var_name}


func test_schema_marks_the_name_fields_unbindable():
	assert_true(bool(GDLinkBrickRegistry.get_property_configs("group").get("method_name", {}).get("no_vl", false)), "Group Method Name")
	assert_true(bool(GDLinkBrickRegistry.get_property_configs("signal_executor").get("signal_name", {}).get("no_vl", false)), "Signal Name")


## Always -> AND -> executor, one tick.
func _run(executor: Dictionary, locals: Dictionary, before_tick := Callable()) -> Array:
	var h = _host([_b("L1", "Listener", "Always", {}), _b("G1", "Gate", "AND", {}), executor],
		[{"from_brick": "L1", "to_brick": "G1"}, {"from_brick": "G1", "to_brick": executor.name}], locals)
	if before_tick.is_valid():
		before_tick.call(h[0])
	h[1]._execute_bricks()
	return h


func _listen_boom(host: Node) -> void:
	host.add_user_signal("boom")
	host.connect("boom", func(): _hits += 1)


func test_signal_name_typed_in_the_brick_works():
	_hits = 0
	_run(_b("S1", "Executor", "Signal", {"signal_name": "boom"}), {}, _listen_boom)
	assert_eq(_hits, 1, "control: the Signal executor runs and emits")


func test_signal_name_from_a_variable_is_ignored():
	_hits = 0
	var props := {"signal_name": ""}
	props.merge(_bound("signal_name", "picked"))
	_run(_b("S1", "Executor", "Signal", props), {"picked": "boom"}, _listen_boom)
	assert_eq(_hits, 0, "the variable did not choose the signal")


func _member() -> Node:
	var member := Node.new()
	member.add_to_group("gdlink_f3_targets")
	add_child_autofree(member)
	return member


func test_group_method_typed_in_the_brick_works():
	var member := _member()
	_run(_b("E1", "Executor", "Group", {"operation": "Call Method", "group_name": "gdlink_f3_targets", "method_name": "set_name",
		"method_arg": "renamed_by_group"}), {})
	assert_eq(String(member.name), "renamed_by_group", "control: Call Method runs")


func test_group_method_from_a_variable_is_ignored():
	var member := _member()
	var props := {"operation": "Call Method", "group_name": "gdlink_f3_targets", "method_name": "", "method_arg": "renamed_by_save"}
	props.merge(_bound("method_name", "picked"))
	_run(_b("E1", "Executor", "Group", props), {"picked": "set_name"})
	assert_ne(String(member.name), "renamed_by_save", "the variable did not choose the method")


func test_group_method_must_be_a_plain_name():
	var member := _member()
	_run(_b("E1", "Executor", "Group", {"operation": "Call Method", "group_name": "gdlink_f3_targets",
		"method_name": "set_name(x)", "method_arg": "odd"}), {})
	assert_ne(String(member.name), "odd", "a method name with punctuation is refused")
