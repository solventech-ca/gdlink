extends "res://addons/gut/test.gd"
## Text a player can control must never become an object or code.
## Godot's str_to_var builds objects ("Object(...)") and runs their scripts; GDLink parses through ValueParse, which
## refuses object constructors. The GDScript gate's script path and function cannot be bound to a variable, whatever
## the scene says (test_graph_code_security.gd covers code in graph text).

const MARKER := "gdlink_parse_payload_ran"
const PAYLOAD_SCRIPT := "res://tests/unit/fixtures/parse_payload_marker.gd"

var LogicBrickRuntime = load("res://tests/unit/helpers/runtime_compat.gd")
var _globals_snapshot := {}

func before_each():
	_globals_snapshot = GDLinkGlobals.global_variables.duplicate(true)
	if Engine.has_meta(MARKER):
		Engine.remove_meta(MARKER)

func after_each():
	GDLinkGlobals.global_variables = _globals_snapshot
	if Engine.has_meta(MARKER):
		Engine.remove_meta(MARKER)

func _object_payloads() -> Array:
	# The constructor forms Godot's parser accepts: plain, spaced, tab / newline separated, a ';' comment in between.
	var tail := 'RefCounted, "script": Resource("%s"))' % PAYLOAD_SCRIPT
	return [
		"Object(" + tail,
		"Object (" + tail,
		"Object\t(" + tail,
		"Object\n(" + tail,
		"Object ;comment\n(" + tail,
	]

func _write_save(slot: int, globals_text: String) -> void:
	var path := "user://gdlink_saves/global_slot_%d.gdvar" % slot
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("user://gdlink_saves"))
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string('{"kind": "gdlink_global_variables", "slot": %d, "version": "1.0", "global_variables": %s}' % [slot, globals_text])
	f.close()

func _load_slot(slot: int) -> void:
	var runtime = LogicBrickRuntime.new()
	var parent := Node.new()
	parent.add_child(runtime)
	add_child(parent)
	runtime.execute_executor({"name": "load_probe", "type": "Executor", "brick_type": "Game",
		"properties": {"mode": "Load Game", "save_slot": slot}}, "load_probe")
	parent.free()

func test_crafted_save_file_never_runs_a_script():
	var slot := 41
	for payload in _object_payloads():
		_write_save(slot, '{"score": %s}' % payload)
		GDLinkGlobals.global_variables = {"score": {"type": "Integer", "value": 7}}
		_load_slot(slot)
		assert_false(Engine.has_meta(MARKER), "loading a save holding %s must not run its script" % payload.c_escape())
		assert_eq(GDLinkGlobals.global_variables.get("score", {}).get("value", null), 7, "a refused save leaves the globals as they were")
	assert_engine_error(_object_payloads().size(), "every refused save is reported")
	DirAccess.remove_absolute(ProjectSettings.globalize_path("user://gdlink_saves/global_slot_%d.gdvar" % slot))

func test_plain_save_still_loads():
	var slot := 42
	_write_save(slot, '{"score": {"type": "Integer", "value": 99}, "pos": {"type": "Vector2", "value": Vector2(1, 2)}}')
	_load_slot(slot)
	assert_eq(GDLinkGlobals.global_variables.get("score", {}).get("value", null), 99, "plain values load")
	assert_eq(GDLinkGlobals.global_variables.get("pos", {}).get("value", null), Vector2(1, 2), "vectors load")
	DirAccess.remove_absolute(ProjectSettings.globalize_path("user://gdlink_saves/global_slot_%d.gdvar" % slot))


func test_editor_panels_parse_through_value_parse():
	# Text typed into the variable panels goes through GDLinkEditorGraph.parse_value, never raw str_to_var.
	var payload := 'Object(RefCounted, "script": Resource("%s"))' % PAYLOAD_SCRIPT
	assert_null(GDLinkEditorGraph.parse_value(payload), "an object description is refused")
	assert_null(GDLinkEditorGraph.parse_value("[1, %s]" % payload), "also inside an array")
	assert_false(Engine.has_meta(MARKER), "the payload script never ran")
	assert_eq(GDLinkEditorGraph.parse_value("Vector2(1, 2)"), Vector2(1, 2), "plain values still parse")
	assert_eq(GDLinkEditorGraph.parse_value("[1, \"a\"]"), [1, "a"])
	for path in ["res://addons/gdlink/editor/variables/global_variables_panel.gd", "res://addons/gdlink/editor/variables/local_variables_panel.gd"]:
		assert_false(FileAccess.get_file_as_string(path).contains("str_to_var("), "%s has no raw str_to_var" % path.get_file())
