@tool
extends GutTest
const EditorLayout = preload("res://addons/gdlink/editor/graph/editor_layout.gd")

## GDLink 2.0 step 6c-2: StateLanesView (State lane presentation split out of logic_bricks_editor.gd), through a real
## editor: frames are built per visible State in side-by-side mode, the editor reads them only through the view,
## State names come from the view's read-only lookup, and a frame deleted by the editor is forgotten by the view.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

var _editor
var _host: Node2D

func _brick(id: String, kind: String, category: String, state_mask: int, x: float) -> Dictionary:
	return {"name": StringName(id), "brick_name": id, "brick_type": kind, "category": category, "dimension": "2D",
		"position": Vector2(x, 100.0), "size": Vector2(520.0, 48.0), "properties": {"state_mask": state_mask},
		"enabled": true, "expanded": false, "user_hidden": false, "brick_color": null}

func before_each():
	_host = Node2D.new()
	_host.name = "LanesHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	_host.set_meta("state_names", {"0": "Idle", "1": "Run"})
	PersistenceManager.new().save_bricks(_host, [
		_brick("a", "Always", "Listener", 1, 0.0), _brick("g", "AND", "Gate", 1, 670.0),
		_brick("b", "Always", "Listener", 2, 0.0), _brick("h", "AND", "Gate", 2, 670.0)],
		[{"from_brick": &"a", "from_port": 0, "to_brick": &"g", "to_port": 0},
		 {"from_brick": &"b", "from_port": 0, "to_brick": &"h", "to_port": 0}], "side_by_side", {"0": "Idle", "1": "Run"})
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame

func after_each():
	_editor.queue_free()
	_host.queue_free()
	await get_tree().process_frame

func test_view_is_wired():
	assert_not_null(_editor.state_lanes, "the editor owns a StateLanesView")
	assert_eq(_editor.state_lanes.graph_edit, _editor.graph_edit, "the view draws on the editor graph")
	assert_eq(_editor.state_lanes.state_panel, _editor.state_panel, "and reads the editor State panel")

func test_side_by_side_frames_per_visible_state():
	_editor.state_view_mode = _editor.StateViewMode.SIDE_BY_SIDE
	_editor.state_panel.visible_mask = 3
	_host.set_meta("state_names", {0: "Idle", 1: "Run"})  # the editor keys State names by index
	_editor._on_visible_states_changed(3)
	_editor.state_lanes._layout_side_by_side()
	_editor.state_lanes._update_graph_frames()
	for frame in range(5):
		await get_tree().process_frame
	var frames: Dictionary = _editor.state_lanes.frames()
	var keys := frames.keys()
	keys.sort()
	assert_eq(keys, [0, 1], "one frame per visible State")
	for k in keys:
		assert_true(is_instance_valid(frames[k]) and frames[k].get_parent() == _editor.graph_edit, "frame %d is in the graph" % k)
	var a: GraphNode = _editor.graph_edit.get_node("a")
	var b: GraphNode = _editor.graph_edit.get_node("b")
	assert_gt(b.position_offset.x, a.position_offset.x, "State 2 lane is laid out to the right of State 1")
	assert_eq(_editor.state_lanes._get_state_name(1), "Run", "State names read through the view")

func test_forget_and_clear_frames():
	_editor.state_view_mode = _editor.StateViewMode.SIDE_BY_SIDE
	_editor.state_panel.visible_mask = 3
	_editor._on_visible_states_changed(3)
	_editor.state_lanes._update_graph_frames()
	await get_tree().process_frame
	var n_before: int = _editor.state_lanes.frames().size()
	assert_gt(n_before, 0, "frames exist")
	_editor.state_lanes.forget_frame(_editor.state_lanes.frames().keys()[0])
	assert_eq(_editor.state_lanes.frames().size(), n_before - 1, "a deleted State frame is forgotten")
	_editor.state_lanes._clear_graph_frames()
	assert_eq(_editor.state_lanes.frames().size(), 0, "clear drops every frame")

# Regression (found 2026-11-25 in 6d-3): EditorLayout's in-place column layout still called the editor for
# _get_lowest_bit_index after it moved to StateLanesView in 6c-2. In-place mode must lay out without errors.
func test_in_place_column_layout():
	_editor.state_view_mode = _editor.StateViewMode.IN_PLACE
	_editor.state_panel.visible_mask = 3
	_editor._on_visible_states_changed(3)
	EditorLayout.reposition_all_columns(_editor)
	await get_tree().process_frame
	var a: GraphNode = _editor.graph_edit.get_node("a")
	var b: GraphNode = _editor.graph_edit.get_node("b")
	assert_true(a.visible and b.visible, "both States visible in place")
	assert_ne(a.position_offset.y, b.position_offset.y, "in place, State 2 stacks below State 1 in the column")

func test_manual_dpi_keeps_columns_and_state_groups_separate():
	var enabled := "gdlink/dpi_scale_override_enabled"
	var value := "gdlink/dpi_scale_value"
	var old_enabled = ProjectSettings.get_setting(enabled, null)
	var old_scale = ProjectSettings.get_setting(value, null)
	ProjectSettings.set_setting(enabled, true)
	ProjectSettings.set_setting(value, 1.5)
	_editor._detect_dpi_scale()
	ProjectSettings.set_setting(enabled, old_enabled)
	ProjectSettings.set_setting(value, old_scale)

	var graph: GraphEdit = _editor.graph_edit
	for child in graph.get_children():
		if child is GraphNode:
			_editor.brick_factory.enforce_brick_width(child)
	var a: GraphNode = graph.get_node("a")
	var g: GraphNode = graph.get_node("g")
	var b: GraphNode = graph.get_node("b")
	_editor.state_panel.visible_mask = 3
	_editor._on_visible_states_changed(3)
	await _editor.edits.create_brick("Executor", "PRINT")
	_editor._on_view_mode_toggled(true)
	await get_tree().process_frame
	assert_gt(g.position_offset.x, a.position_offset.x + a.size.x, "side-by-side leaves a column gap")
	var executor: GraphNode
	for brick in graph.get_children():
		if brick is GraphNode and brick.category == "Executor":
			executor = brick
	assert_not_null(executor)
	if executor:
		assert_gt(b.position_offset.x, executor.position_offset.x + executor.size.x, "the next State clears the Executor")
	_editor._on_view_mode_toggled(false)
	_editor._on_visible_states_changed(3)
	await get_tree().process_frame
	assert_gt(g.position_offset.x, a.position_offset.x + a.size.x, "in place leaves a column gap")
