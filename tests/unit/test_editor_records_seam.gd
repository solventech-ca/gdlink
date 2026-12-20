@tool
extends GutTest

## GDLink 2.0 step 6b: the editor goes through the records seam (GDLinkEditorGraph) for undo snapshots, the save
## merge, lane / hide projections, state masks, Flow Sweep design, variable rename, clipboard variables and paste.
## These are controller-level checks on a real LogicBricksEditor; the transforms themselves are
## covered by test_editor_graph_parity.gd. The mid-filter Ctrl+S, explicit disconnect and undo-restores-all-States
## cases are in test_editor_hidden_connection_save.gd.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

class FailingPersistence extends "res://addons/gdlink/editor/graph/persistence_manager.gd":
	var calls := 0
	func save_bricks(_target_node: Node, _bricks: Array, _connections: Array, _state_view_mode: String = "in_place", _state_names: Dictionary = {}, _active_state_color: String = "#FF4C4C", _state_colors: Dictionary = {}) -> bool:
		calls += 1
		return false

var _editor
var _host: Node2D

func _brick(id: String, kind: String, category: String, state_mask: int, x: float, extra := {}) -> Dictionary:
	var props := {"state_mask": state_mask}
	props.merge(extra, true)
	return {"name": StringName(id), "brick_name": id, "brick_type": kind, "category": category, "dimension": "2D",
		"position": Vector2(x, 100.0), "size": Vector2(520.0, 48.0), "properties": props, "enabled": true,
		"expanded": false, "user_hidden": false, "brick_color": null}

func _edge(from_id: String, to_id: String) -> Dictionary:
	return {"from_brick": StringName(from_id), "from_port": 0, "to_brick": StringName(to_id), "to_port": 0}

func _open(bricks: Array, edges: Array) -> void:
	_host = Node2D.new()
	_host.name = "SeamHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	if not bricks.is_empty():
		PersistenceManager.new().save_bricks(_host, bricks, edges, "side_by_side")
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame

func after_each():
	if _editor:
		_editor.queue_free()
		_editor = null
	if _host:
		_host.queue_free()
		_host = null
	await get_tree().process_frame

func _graph_nodes() -> Array:
	var out := []
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and not String(child.name).begins_with("StateHeader"):
			out.append(child)
	return out

func _mask_of(name: String) -> int:
	var node = _editor.graph_edit.get_node_or_null(NodePath(name))
	return int(node.properties.get("state_mask", 1)) if node else -1

func test_failed_save_keeps_pending_disconnections():
	await _open([_brick("a", "Always", "Listener", 1, 0.0), _brick("g", "AND", "Gate", 1, 670.0)], [_edge("a", "g")])
	var real = _editor.persistence_manager
	var failing := FailingPersistence.new()
	_editor.persistence_manager = failing
	_editor._on_disconnection_request("a", 0, "g", 0)
	assert_eq(_editor._explicit_connection_removals.size(), 1, "the disconnect is pending")
	_editor.save_bricks(true)
	assert_eq(failing.calls, 1, "the save reached persistence")
	assert_eq(_editor._explicit_connection_removals.size(), 1, "an aborted save keeps the pending disconnect")
	_editor.persistence_manager = real
	_editor.save_bricks(true)
	assert_eq(_editor._explicit_connection_removals.size(), 0, "a successful save clears it")
	assert_eq(PersistenceManager.read_graph(_host).get("connections", []).size(), 0, "and the disconnect is stored")

func test_state_mask_edit_through_the_seam():
	await _open([_brick("a", "Always", "Listener", 1, 0.0), _brick("b", "Always", "Listener", 2, 0.0),
		_brick("p", "PRINT", "Executor", 1, 1340.0)], [])
	for n in _graph_nodes():
		n.selected = String(n.name) in ["a", "b"]
	_editor.state_panel.set_active_edit_state(1)
	_editor.edits.modify_selected_bricks_state("ADD")
	assert_eq([_mask_of("a"), _mask_of("b"), _mask_of("p")], [3, 2, 1], "ADD State 2 on the selection only")
	_editor.state_panel.set_active_edit_state(0)
	_editor.edits.modify_selected_bricks_state("REMOVE")
	assert_eq([_mask_of("a"), _mask_of("b")], [2, 2], "REMOVE State 1 (b was not in it)")
	_editor.state_panel.set_active_edit_state(1)
	_editor.edits.modify_selected_bricks_state("REMOVE")
	assert_eq([_mask_of("a"), _mask_of("b")], [1, 1], "a mask cleared to 0 falls back to State 1")
	for e in get_errors():
		if e.contains_text("Defaulting to State 1"):
			e.handled = true
	var stored: Array = PersistenceManager.read_graph(_host).get("bricks", [])
	var masks := {}
	for b in stored:
		masks[str(b.name)] = int(b.get("properties", {}).get("state_mask", 1))
	assert_eq([masks.get("a"), masks.get("b")], [1, 1], "the edit is saved")

func test_repeat_paste_from_one_payload_and_same_name_endpoint():
	await _open([_brick("keep", "Always", "Listener", 1, 0.0)], [])
	_editor.clipboard_data = {
		"bricks": [_brick("src_l", "Always", "Listener", 1, 0.0), _brick("src_g", "AND", "Gate", 1, 670.0)],
		"connections": [_edge("src_l", "src_g"), _edge("keep", "src_g")],  # "keep" is not in the copy: same-name endpoint
	}
	var before := var_to_str(_editor.clipboard_data)
	_editor.state_panel.set_active_edit_state(0)
	await _editor._paste_clipboard_data("Paste")
	_editor.state_panel.set_active_edit_state(2)
	await _editor._paste_clipboard_data("Paste")
	assert_eq(var_to_str(_editor.clipboard_data), before, "pasting does not modify the clipboard payload")
	var pasted := []
	for n in _graph_nodes():
		if String(n.name) != "keep":
			pasted.append(n)
	assert_eq(pasted.size(), 4, "two pastes of two bricks")
	var names := {}
	var masks := []
	for n in pasted:
		names[String(n.name)] = true
		masks.append(int(n.properties.get("state_mask", 1)))
	masks.sort()
	assert_eq(names.size(), 4, "every pasted brick has its own id")
	assert_false(names.has("src_l") or names.has("src_g") or names.has("keep"), "no pasted id reuses an existing or source name")
	assert_eq(masks, [1, 1, 4, 4], "each paste goes to its own active State")
	var stored: Array = PersistenceManager.read_graph(_host).get("connections", [])
	var from_keep := 0
	for c in stored:
		if str(c.from_brick) == "keep":
			from_keep += 1
	assert_eq(stored.size(), 4, "internal edge twice + the same-name endpoint edge twice")
	assert_eq(from_keep, 2, "an endpoint outside the copy attaches to the existing brick of that name (1.x behaviour, kept)")

func test_undo_paste_into_empty_host():
	await _open([], [])
	assert_eq(_graph_nodes().size(), 0, "empty host")
	_editor.clipboard_data = {"bricks": [_brick("x", "Always", "Listener", 1, 0.0), _brick("y", "AND", "Gate", 1, 670.0)],
		"connections": [_edge("x", "y")]}
	await _editor._paste_clipboard_data("Paste")
	assert_eq(_graph_nodes().size(), 2, "pasted")
	assert_true(_editor.current_undo_manager.can_undo(), "the paste is one undo step")
	await _editor.history._perform_undo()
	for frame in range(10):
		await get_tree().process_frame
	assert_eq(_graph_nodes().size(), 0, "undo removes the whole paste")
	assert_eq(_editor.graph_edit.get_connection_list().size(), 0, "and its edge")

func test_variable_rename_through_the_seam():
	# Audio Value: a registry variable_name binding whose scope comes from its "scope" property.
	await _open([_brick("a", "Audio Value", "Listener", 1, 0.0, {"variable_name": "hp", "scope": "Local"}),
		_brick("g", "Audio Value", "Listener", 1, 0.0, {"variable_name": "hp", "scope": "Global"})], [])
	var open_count: int = _editor.edits.rename_variable_references_in_open_graph("Local", "hp", "health")
	assert_eq(open_count, 1, "only the Local binding is renamed in the open graph")
	var a = _editor.graph_edit.get_node_or_null("a")
	assert_eq(a.properties.get("variable_name"), "health", "the open brick is updated")
	var saved_count: int = _editor.edits.rename_variable_references_in_saved_metadata(_host, "Global", "hp", "life")
	assert_eq(saved_count, 1, "only the Global binding is renamed in saved metadata")
	var stored := {}
	for b in PersistenceManager.read_graph(_host).get("bricks", []):
		stored[str(b.name)] = b.get("properties", {}).get("variable_name")
	assert_eq(stored.get("g"), "life", "saved metadata updated")

func test_scene_rename_skips_active_graph_but_visits_its_children():
	var binding := _brick("g", "Audio Value", "Listener", 1, 0.0, {"variable_name": "hp", "scope": "Global"})
	await _open([binding], [])
	var child := Node2D.new()
	_host.add_child(child)
	PersistenceManager.new().save_bricks(child, [binding], [], "side_by_side")
	var changed: int = _editor.edits.scene_renames.rename_in_tree(_host, "hp", "life", _host)
	assert_eq(changed, 1, "only the child needs its saved references updated")
	assert_eq(PersistenceManager.read_graph(_host).bricks[0].properties.variable_name, "hp", "active graph skipped")
	assert_eq(PersistenceManager.read_graph(child).bricks[0].properties.variable_name, "life", "child updated")

func test_flow_sweep_design_through_the_seam():
	await _open([_brick("l", "Always", "Listener", 1, 0.0), _brick("g", "AND", "Gate", 1, 670.0),
		_brick("p", "PRINT", "Executor", 1, 1340.0)], [_edge("l", "g"), _edge("g", "p")])
	_editor.visual_debug._rebuild_flow_sweep_design_preview()
	var ids := []
	for entry in _editor.visual_debug._flow_sweep_queue:
		ids.append("%s:%s" % [entry[0].brick_id, entry[0].category])
	assert_eq(ids, ["l:listener", "g:connection", "g:gate", "p:connection", "p:executor"], "design path from the Listener")
