@tool
extends GutTest

## 2.0.0-beta1 B4: editor layout lock. Where every brick and State frame lands after load (both view modes), add,
## paste, undo and a view switch, through a real editor, compared with res://tests/fixtures/editor_layout_golden.json.
## Recorded with the editor that waited counted frames for its layout; the frame-free layout must land everything in
## the same place. Re-record: run this file with GDLINK_WRITE_EDITOR_LAYOUT_GOLDEN=1.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

const GOLDEN_PATH := "res://tests/fixtures/editor_layout_golden.json"
const SETTLE_FRAMES := 30
const TOLERANCE := 0.01

var _editor
var _host: Node2D


## Saved positions as a saved graph has them: one column per category, stacked in fixture order.
var _next_y := {}

func _brick(id: String, kind: String, category: String, mask: int, expanded: bool, props := {}) -> Dictionary:
	var p: Dictionary = props.duplicate()
	p["state_mask"] = mask
	var y: float = _next_y.get(category, 100.0)
	_next_y[category] = y + 120.0
	var x: float = {"Listener": 0.0, "Gate": 670.0, "Executor": 1340.0}[category]
	return {"name": StringName(id), "brick_name": id, "brick_type": kind, "category": category, "dimension": "2D",
		"position": Vector2(x, y), "size": Vector2(520.0, 48.0), "properties": p,
		"enabled": true, "expanded": expanded, "user_hidden": false, "brick_color": null}


## Two States, a mix of collapsed and expanded bricks, including a Motion brick whose rows depend on its options.
func _graph(view_mode: String) -> void:
	_host = Node2D.new()
	_host.name = "LayoutHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	_host.set_meta("state_names", {0: "Idle", 1: "Run"})
	_next_y = {}
	PersistenceManager.new().save_bricks(_host, [
		_brick("always_1", "Always", "Listener", 1, false),
		_brick("keys_1", "Keyboard", "Listener", 1, true),
		_brick("and_1", "AND", "Gate", 1, false),
		_brick("move_1", "Motion2D", "Executor", 1, true, {"character_jump": true}),
		_brick("print_1", "PRINT", "Executor", 1, true, {"message": "hello"}),
		_brick("always_2", "Always", "Listener", 2, true),
		_brick("or_2", "OR", "Gate", 2, false),
		_brick("print_2", "PRINT", "Executor", 2, false),
		_brick("both", "Always", "Listener", 3, false)],
		[{"from_brick": &"always_1", "from_port": 0, "to_brick": &"and_1", "to_port": 0},
		 {"from_brick": &"keys_1", "from_port": 0, "to_brick": &"and_1", "to_port": 0},
		 {"from_brick": &"and_1", "from_port": 0, "to_brick": &"move_1", "to_port": 0},
		 {"from_brick": &"and_1", "from_port": 0, "to_brick": &"print_1", "to_port": 0},
		 {"from_brick": &"always_2", "from_port": 0, "to_brick": &"or_2", "to_port": 0},
		 {"from_brick": &"or_2", "from_port": 0, "to_brick": &"print_2", "to_port": 0}],
		view_mode, {0: "Idle", 1: "Run"})
	_editor = LogicBricksEditor.new()
	add_child(_editor)


var _settle_frames := SETTLE_FRAMES


func _settle() -> void:
	for frame in _settle_frames:
		await get_tree().process_frame


func after_each():
	if _editor:
		_editor.queue_free()
	if _host:
		_host.queue_free()
	_editor = null
	_host = null
	await get_tree().process_frame


const FIXTURE_NAMES := ["always_1", "keys_1", "and_1", "move_1", "print_1", "always_2", "or_2", "print_2", "both"]
var _aliases := {}  # generated brick name -> "new_<n>", in the order first seen (generated names differ run to run)


## Every brick and frame in the graph: name -> [x, y, w, h, visible]. Bricks made by add/paste are keyed new_<n>.
func _snapshot() -> Dictionary:
	var out := {}
	for child in _editor.graph_edit.get_children():
		if not child is GraphElement:
			continue
		var name := String(child.name)
		var key := "frame:" + name if child is GraphFrame else name
		if not child is GraphFrame and not name in FIXTURE_NAMES:
			if not _aliases.has(name):
				_aliases[name] = "new_%d" % _aliases.size()
			key = _aliases[name]
		out[key] = [snappedf(child.position_offset.x, 0.01), snappedf(child.position_offset.y, 0.01),
			snappedf(child.size.x, 0.01), snappedf(child.size.y, 0.01), child.visible]
	return out


## The scenarios, each a settled snapshot.
func _scenarios() -> Dictionary:
	var c := {}
	for mode in ["side_by_side", "in_place"]:
		_aliases.clear()
		_graph(mode)
		_editor.set_selected_object(_host)
		await _settle()
		c["load_" + mode] = _snapshot()

		await _editor.edits.create_brick("Executor", "PRINT")
		await _settle()
		c["add_" + mode] = _snapshot()

		await _editor.edits.paste_payload({"bricks": [
			{"name": "src_l", "category": "Listener", "brick_type": "Always", "properties": {"state_mask": 1}, "position": Vector2(10, 10)},
			{"name": "src_g", "category": "Gate", "brick_type": "AND", "properties": {"state_mask": 1}, "position": Vector2(400, 10)}],
			"connections": [{"from_brick": "src_l", "from_port": 0, "to_brick": "src_g", "to_port": 0}]}, "Paste")
		await _settle()
		c["paste_" + mode] = _snapshot()

		await _editor.history._perform_undo()
		await _settle()
		c["undo_" + mode] = _snapshot()
		await after_each()

	_aliases.clear()
	_graph("side_by_side")
	_editor.set_selected_object(_host)
	await _settle()
	_editor.state_panel.get_meta("view_mode_button").button_pressed = false  # switch to in place
	await _settle()
	c["switch_to_in_place"] = _snapshot()
	return c


func _golden() -> Dictionary:
	var f := FileAccess.open(GOLDEN_PATH, FileAccess.READ)
	assert_not_null(f, "missing " + GOLDEN_PATH)
	return {} if f == null else JSON.parse_string(f.get_as_text())


func _compare_layout(cases: Dictionary, golden: Dictionary, label: String) -> void:
	assert_eq(cases.keys().size(), golden.keys().size(), "%s: scenario count" % label)
	for scenario in golden:
		var want: Dictionary = golden[scenario]
		var got: Dictionary = cases.get(scenario, {})
		var want_keys := want.keys()
		var got_keys := got.keys()
		want_keys.sort()
		got_keys.sort()
		assert_eq(got_keys, want_keys, "%s %s: the same bricks and frames" % [label, scenario])
		for key in want:
			if not got.has(key):
				continue
			var w: Array = want[key]
			var g: Array = got[key]
			var same: bool = g[4] == w[4]
			for i in 4:
				same = same and absf(float(g[i]) - float(w[i])) <= TOLERANCE
			assert_true(same, "%s %s %s: got %s, want %s" % [label, scenario, key, str(g), str(w)])


func test_editor_layout_matches_golden():
	_settle_frames = SETTLE_FRAMES
	var cases: Dictionary = await _scenarios()
	if OS.get_environment("GDLINK_WRITE_EDITOR_LAYOUT_GOLDEN") == "1":
		var f := FileAccess.open(GOLDEN_PATH, FileAccess.WRITE)
		f.store_string(JSON.stringify(cases, "\t", true))
		f.close()
		pass_test("golden written: %d scenarios" % cases.size())
		return
	_compare_layout(cases, _golden(), "settled")


## The layout is final when each edit returns: no frame has to pass before bricks and frames are in place.
func test_layout_is_final_without_waiting_frames():
	_settle_frames = 0
	var cases: Dictionary = await _scenarios()
	_settle_frames = SETTLE_FRAMES
	_compare_layout(cases, _golden(), "no frames")
