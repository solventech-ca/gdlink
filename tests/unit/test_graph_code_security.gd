extends "res://addons/gut/test.gd"
## Text in a graph never runs as code (GDLink 2.0 threat model F1).
## A pasted, preset or shared graph can carry any text. The 1.x Expression gate and the GDScript gate's Inline Code
## mode ran that text through Godot's Expression, which reaches the OS singleton via instance_from_id() and object
## construction via str_to_var(). 2.0 removed both: such a brick or field is dropped when the graph loads, so the
## payload below never runs. The GDScript gate only calls a function of a project script (res://**.gd).
const _GraphStore = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")  # writes graphs in the 2.0 format

const MARKER := "gdlink_parse_payload_ran"
const PAYLOAD_SCRIPT := "res://tests/unit/fixtures/parse_payload_marker.gd"
const GATE_SCRIPT := "res://tests/unit/fixtures/gdscript_gate_fixture.gd"
const ATTACK := 'str_to_var(\'Object(RefCounted, "script": Resource("%s"))\') != null' % PAYLOAD_SCRIPT


func before_each():
	if Engine.has_meta(MARKER):
		Engine.remove_meta(MARKER)


func after_each():
	if Engine.has_meta(MARKER):
		Engine.remove_meta(MARKER)


func _host(bricks: Array, conns: Array, locals := {}) -> Array:
	var game_obj := Node2D.new()
	game_obj.name = "GameObject"
	add_child_autofree(game_obj)
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "LogicRuntime"
	game_obj.set_meta("logic_bricks_data", _GraphStore.stored_from_records({"bricks": bricks, "connections": conns}))
	game_obj.set_meta("local_variables", locals)
	game_obj.set_meta("_logic_state_mask", 1)
	game_obj.add_child(runtime)  # _ready loads the graph set above
	runtime.state_mask = 1
	return [game_obj, runtime]


func _b(name: String, type: String, brick_type: String, props: Dictionary) -> Dictionary:
	props["state_mask"] = props.get("state_mask", 1)
	return {"name": name, "category": type, "brick_type": brick_type, "enabled": true, "properties": props}


## Always -> gate -> counter += 1; returns the counter after `ticks` ticks.
func _run_gate(gate: Dictionary, locals := {}, ticks := 3) -> float:
	locals["counter"] = 0.0
	var h = _host([
		_b("L1", "Listener", "Always", {}), gate,
		_b("A1", "Executor", "Variable",
			{"operation": "Add", "property_name": "counter", "value_type": "Number", "numeric_value": 1.0, "scope": "Local"})],
		[{"from_brick": "L1", "to_brick": gate.name}, {"from_brick": gate.name, "to_brick": "A1"}], locals)
	for i in ticks:
		h[1]._execute_bricks()
	return float(h[0].get_meta("local_variables")["counter"])


func test_no_expression_gate_in_this_build():
	assert_false(ClassDB.class_exists("ExpressionGate"), "the Expression gate class is gone")
	assert_false(GDLinkBrickRegistry.has_brick("expression"), "no Expression brick in the catalogue")
	assert_true(GDLinkBrickRegistry.has_brick("gdscript"), "the GDScript gate stays")
	assert_false(GDLinkBrickRegistry.get_property_configs("gdscript").has("inline_code"), "no inline code field")


func test_expression_gate_text_from_a_graph_never_runs():
	var counter := _run_gate(_b("G1", "Gate", "Expression", {"expression": ATTACK}))
	assert_false(Engine.has_meta(MARKER), "the expression text must never run")
	assert_eq(counter, 0.0, "the unknown gate is dropped with its connections, so nothing fires")


func test_os_reach_through_instance_from_id_never_runs():
	# The probe that found F1: Expression reached OS through its object id. Shared graphs must not get this far.
	var reach := "instance_from_id(%d).set_meta('%s', true)" % [Engine.get_instance_id(), MARKER]
	_run_gate(_b("G1", "Gate", "Expression", {"expression": reach}))
	_run_gate(_b("G2", "Gate", "GDScript", {"mode": "Inline Code", "inline_code": "return " + reach,
		"script_path": GATE_SCRIPT, "function_name": "is_closed"}))
	assert_false(Engine.has_meta(MARKER), "no graph text reaches an engine object")


func test_legacy_inline_code_never_runs():
	# The legacy fields are dropped at load; only the project script decides (is_closed() returns false).
	var counter := _run_gate(_b("G1", "Gate", "GDScript", {"mode": "Inline Code", "inline_code": "return " + ATTACK,
		"script_path": GATE_SCRIPT, "function_name": "is_closed"}))
	assert_false(Engine.has_meta(MARKER), "inline code must never run")
	assert_eq(counter, 0.0, "the project function decides, not the inline text")


func test_gdscript_gate_calls_its_project_script():
	assert_eq(_run_gate(_b("G1", "Gate", "GDScript", {"script_path": GATE_SCRIPT})), 3.0, "evaluate() returns true")
	assert_eq(_run_gate(_b("G1", "Gate", "GDScript", {"script_path": GATE_SCRIPT, "function_name": "is_closed"})), 0.0,
		"Function Name picks the function")


func test_gdscript_gate_refuses_a_function_name_that_is_not_one():
	assert_eq(_run_gate(_b("G1", "Gate", "GDScript", {"script_path": GATE_SCRIPT, "function_name": "evaluate(); x"})), 0.0)
	assert_eq(_run_gate(_b("G1", "Gate", "GDScript", {"script_path": GATE_SCRIPT, "function_name": "no_such_function"})), 0.0)
	assert_engine_error("not a function name", "a malformed name is refused")
	assert_engine_error("no such function", "a missing function is refused")


func test_gdscript_gate_script_path_ignores_a_variable_binding():
	var counter := _run_gate(_b("G1", "Gate", "GDScript", {
		"script_path": GATE_SCRIPT, "function_name": "is_closed",
		"script_path_var_mode": true, "script_path_var_scope": false, "script_path_var_name": "typed"}),
		{"typed": PAYLOAD_SCRIPT})
	assert_false(Engine.has_meta(MARKER), "a variable never chooses the script")
	assert_eq(counter, 0.0)
