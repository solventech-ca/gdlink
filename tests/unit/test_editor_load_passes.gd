@tool
extends GutTest

## Opening, undoing or pasting on a graph lays it out a fixed number of times, however many bricks it has. One pass per
## brick made a graph of 225 bricks take a minute to open.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const BRICKS := 24

var _editor
var _host: Node3D


## The editor, counting its State and layout passes.
class CountingEditor:
	extends "res://addons/gdlink/editor/logic_bricks_editor.gd"
	var passes := 0

	func _on_visible_states_changed(mask: int):
		passes += 1
		super(mask)


func before_each() -> void:
	_host = Node3D.new()
	add_child_autofree(_host)
	var bricks := []
	for i in BRICKS:
		bricks.append({"name": StringName("b%d" % i), "brick_name": "b%d" % i, "brick_type": "Always",
			"category": "Listener", "dimension": "3D", "position": Vector2(0, 100.0 * i), "size": Vector2(520, 48),
			"properties": {"state_mask": 1 if i < BRICKS - 1 else 2}, "enabled": true, "expanded": false,
			"user_hidden": false, "brick_color": null})
	PersistenceManager.new().save_bricks(_host, bricks, [], "side_by_side", {})
	_editor = CountingEditor.new()
	add_child_autofree(_editor)
	await wait_process_frames(3)
	_editor.passes = 0


func _brick_count() -> int:
	return _editor.graph_edit.get_children().filter(func(c): return c is GraphNode).size()


func test_opening_a_graph_lays_it_out_a_fixed_number_of_times() -> void:
	_editor.set_selected_object(_host)
	await wait_process_frames(5)
	assert_eq(_brick_count(), BRICKS, "every brick is built")
	assert_between(_editor.passes, 1, 3, "layout passes for %d bricks" % BRICKS)


func test_undo_of_many_bricks_lays_out_once_and_restores_dots_and_runtime() -> void:
	_editor.set_selected_object(_host)
	await wait_process_frames(5)
	var full: Dictionary = _editor.history._serialize_graph_state()
	for child in _editor.graph_edit.get_children():
		if child is GraphNode:
			child.free()
	_editor.state_lanes._update_state_panel_dots()
	assert_eq(_editor.state_panel.occupied_states, 0, "no dots without bricks")
	var runtime := _host.get_node_or_null("GDLinkRuntime")
	if runtime:
		runtime.free()
	_editor.passes = 0
	_editor.history._apply_graph_state(full)
	await wait_process_frames(5)
	assert_eq(_brick_count(), BRICKS, "every brick is back")
	assert_between(_editor.passes, 1, 3, "layout passes for %d bricks" % BRICKS)
	assert_eq(_editor.state_panel.occupied_states, 3, "both States show their dot again")
	assert_not_null(_host.get_node_or_null("GDLinkRuntime"), "the runtime is attached again")


func test_bricks_added_in_one_frame_share_one_pass() -> void:
	_editor.set_selected_object(_host)
	await wait_process_frames(5)
	_editor.passes = 0
	for i in 10:
		_editor.brick_factory.create_brick({"category": "Gate", "brick_type": "AND", "name": "new%d" % i,
			"properties": {"state_mask": 1}}, _editor.graph_edit)
	await wait_process_frames(3)
	assert_eq(_editor.passes, 1, "one pass for ten bricks")
