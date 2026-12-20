@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## GDLink 2.0 step 6d (option B): GraphEditCommands, the single writer for edit commands, through a real editor.
## 6d-3: hide / unhide.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const GraphEditCommands = preload("res://addons/gdlink/editor/graph/graph_edit_commands.gd")

var _editor
var _host: Node2D

func _brick(id: String, kind: String, category: String, x: float) -> Dictionary:
	return {"name": StringName(id), "brick_name": id, "brick_type": kind, "category": category, "dimension": "2D",
		"position": Vector2(x, 100.0), "size": Vector2(520.0, 48.0), "properties": {"state_mask": 1},
		"enabled": true, "expanded": false, "user_hidden": false, "brick_color": null}

func before_each():
	_host = Node2D.new()
	_host.name = "EditsHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	PersistenceManager.new().save_bricks(_host, [_brick("a", "Always", "Listener", 0.0), _brick("g", "AND", "Gate", 670.0),
		_brick("b", "Always", "Listener", 0.0)],
		[{"from_brick": &"a", "from_port": 0, "to_brick": &"g", "to_port": 0}], "in_place")
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame

func after_each():
	_editor.queue_free()
	_host.queue_free()
	await get_tree().process_frame

func _node(n: String) -> BrickNode:
	return _editor.graph_edit.get_node(n)

func test_switching_hosts_restores_dimension_graph_and_undo_history():
	var original_history = _editor.current_undo_manager
	_editor.edits.set_state_name(1, "Chase")
	var other := Node3D.new()
	_host.add_child(other)
	_editor.set_selected_object(other)
	assert_eq(_editor.brick_factory.selected_dimension, "3D")
	assert_ne(_editor.current_undo_manager, original_history, "separate history on the second host")
	assert_false(_editor.current_undo_manager.can_undo(), "no edits inherited")
	assert_null(_editor.graph_edit.get_node_or_null("a"))
	_editor.set_selected_object(_host)
	assert_eq(_editor.brick_factory.selected_dimension, "2D")
	assert_eq(_editor.current_undo_manager, original_history)
	assert_true(_editor.current_undo_manager.can_undo(), "the original edit remains undoable")
	assert_not_null(_editor.graph_edit.get_node_or_null("a"))

func test_editor_owns_the_commands():
	assert_true(_editor.edits is GraphEditCommands, "the editor owns GraphEditCommands")

func test_hide_selected_hides_connected_and_unhide_restores():
	for n in ["a", "g", "b"]:
		_node(n).selected = n == "a"
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.hide_selected_bricks()
	assert_eq([_node("a").visible, _node("g").visible, _node("b").visible], [false, false, true],
		"the selection and its directly connected brick are hidden")
	assert_eq([_node("a").user_hidden, _node("g").user_hidden], [true, true],
		"user_hidden is written on the records")
	assert_eq(_editor.graph_edit.get_connection_list().size(), 0, "their edge leaves the view")
	assert_eq(_editor.state_view.hidden_connections.size(), 1, "and is kept in the editor hidden-edge cache")
	assert_eq(_editor.edits.hidden_brick_count(), 2, "two bricks hidden")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")
	_editor.edits.unhide_all_bricks()
	await get_tree().process_frame
	assert_eq([_node("a").visible, _node("g").visible], [true, true], "unhide shows them again")
	assert_false(_node("a").user_hidden, "user_hidden cleared")
	assert_eq(_editor.graph_edit.get_connection_list().size(), 1, "the edge is back")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 2, "one more undo step")

func test_hide_unselected():
	for n in ["a", "g", "b"]:
		_node(n).selected = n == "b"
	_editor.edits.hide_unselected_bricks()
	assert_eq([_node("a").visible, _node("g").visible, _node("b").visible], [false, false, true], "all but the selection hidden")
	assert_eq(_editor.edits.hidden_brick_count(), 2, "two hidden")

# ---- 6d-4a: brick colors, expand / collapse all ----

func test_apply_color_to_selected_bricks():
	for n in ["a", "g", "b"]:
		_node(n).selected = n != "b"
	_editor.selected_bricks.clear()
	for n in ["a", "g"]:
		_editor.selected_bricks.append(_node(n))
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.apply_color_to_selection(Color.RED)
	assert_eq([_node("a").brick_color, _node("g").brick_color], [Color.RED, Color.RED],
		"brick_color written on the selected bricks")
	assert_false(_node("b").brick_color is Color and _node("b").brick_color == Color.RED, "unselected brick unchanged")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")

func test_collapse_and_expand_all_visible():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	# The fixture bricks start collapsed: expand first (a no-op change is not recorded by the undo manager).
	_editor.edits.toggle_expand_all(true)
	for n in ["a", "g", "b"]:
		assert_eq(_node(n).expanded, true, "%s expanded" % n)
	_editor.edits.toggle_expand_all(false)
	for n in ["a", "g", "b"]:
		assert_eq(_node(n).expanded, false, "%s collapsed" % n)
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 2, "one undo step each")

# ---- 6d-4b: State names and colors ----

func test_rename_state_records_delta_and_updates_panel():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.set_state_name(1, "Run")
	assert_eq(_editor._editing_node.get_meta("state_names", {}).get(1), "Run", "name stored on the edited node")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")
	_editor.edits.set_state_name(1, "Run")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "same name: no undo step")
	_editor.edits.set_state_name(1, "")
	assert_false(_editor._editing_node.get_meta("state_names", {}).has(1), "an empty name removes it")

func test_state_custom_color():
	_editor.edits.set_state_custom_color(2, Color.BLUE)
	assert_eq(_editor._state_metadata.get("2", {}).get("color"), Color.BLUE.to_html(), "editor State metadata keeps the color")
	assert_eq(_editor._editing_node.get_meta("state_colors", {}).get(2), Color.BLUE.to_html(), "and the edited node")

# ---- 6d-5a: connections, initial State, delete ----

func test_disconnect_then_connect_tracks_explicit_removal():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor._on_disconnection_request("a", 0, "g", 0)
	assert_eq(_editor.graph_edit.get_connection_list().size(), 0, "edge removed")
	assert_true(_editor._explicit_connection_removals.has("a:0->g:0"), "explicit removal remembered for the save merge")
	assert_true(_editor._node_dirty, "dirty")
	_editor._on_connection_request("a", 0, "g", 0)
	assert_eq(_editor.graph_edit.get_connection_list().size(), 1, "edge back")
	assert_false(_editor._explicit_connection_removals.has("a:0->g:0"), "no longer a removal")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 2, "one undo step each")

func test_restore_replays_edges_without_a_command():
	_editor._on_disconnection_request("a", 0, "g", 0)
	var steps: int = _editor.current_undo_manager.get_history_size()
	_editor._restoring_state = true
	_editor._on_connection_request("a", 0, "g", 0)
	_editor._restoring_state = false
	assert_eq(_editor.graph_edit.get_connection_list().size(), 1, "restore reconnects")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps, "and records no undo step")

func test_initial_state():
	_editor.edits.set_initial_state(2)
	assert_eq(_editor.selected_object.get_meta("initial_state", 0), 2, "initial State stored on the host")
	_editor._restoring_state = true
	_editor._on_initial_state_changed(0)
	_editor._restoring_state = false
	assert_eq(_editor.selected_object.get_meta("initial_state", 0), 2, "a load-time panel update is not an edit")

func test_delete_brick_with_undo_removes_its_edges():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.delete_brick_with_undo(_node("g"))
	assert_null(_editor.graph_edit.get_node_or_null("g"), "brick freed")
	assert_eq(_editor.graph_edit.get_connection_list().size(), 0, "its edge removed")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")

# ---- dead wiring removed (6d-5b): the brick X button reaches the commands through BrickFactory.brick_deleted ----

func test_x_button_deletes_an_auto_inserted_gate_with_undo():
	var e = _editor.brick_factory.create_brick({"category": "Executor", "brick_type": "PRINT",
		"position": Vector2(1340, 300), "properties": {"state_mask": 1}}, _editor.graph_edit)
	await _editor._on_auto_gate_needed("b", String(e.name))
	var gate: BrickNode = null
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and child != _node("g") and child.category == "Gate":
			gate = child
	assert_not_null(gate, "an AND gate was inserted between b and e")
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.brick_factory.brick_deleted.emit(gate)  # what the X button emits
	await get_tree().process_frame
	assert_false(is_instance_valid(gate), "the gate is deleted")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "with one undo step")

# ---- 6d-5b: create ----

func _bricks_named_like(prefix: String) -> int:
	var n := 0
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and String(child.name).begins_with(prefix):
			n += 1
	return n

func test_create_brick_places_it_and_records_one_undo_step():
	var before: int = _editor.graph_edit.get_child_count()
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	await _editor.edits.create_brick("Listener", "Always")
	assert_eq(_editor.graph_edit.get_child_count(), before + 1, "one brick created")
	assert_true(_editor._node_dirty, "dirty")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")

func test_rapid_label_edits_undo_together_and_survive_reopening():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	var field: LineEdit = _node("a").find_child("BrickNameEdit", true, false)
	assert_not_null(field, "the listener has an editable label")
	if field == null:
		return
	for label in ["W", "Wa", "Water"]:
		field.text = label
		field.text_changed.emit(label)
	await get_tree().process_frame
	_editor._flush_property_debounce()
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "typing creates one undo step")
	await _editor.history._perform_undo()
	assert_eq(_node("a").brick_name, "a", "one undo restores the original label")
	await _editor.history._perform_redo()
	assert_eq(_node("a").brick_name, "Water", "redo restores the final label")
	_editor.queue_free()
	await get_tree().process_frame
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame
	assert_eq(_node("a").brick_name, "Water", "another editor reads the saved label from the host")

func test_create_brick_at_position():
	var before: int = _editor.graph_edit.get_child_count()
	_editor.edits.create_brick_at("Gate", Vector2(40, 60))
	assert_eq(_editor.graph_edit.get_child_count(), before + 1, "Shift+A brick created")

func test_positioned_executor_matches_the_host_dimension():
	await _check_positioned_executor("Motion2D")
	var spatial := Node3D.new()
	add_child_autofree(spatial)
	var runtime: Node = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "GDLinkRuntime"
	spatial.add_child(runtime)
	_editor.set_selected_object(spatial)
	for frame in range(20):
		await get_tree().process_frame
	await _check_positioned_executor("Motion3D")

func _check_positioned_executor(expected: String) -> void:
	var graph: GraphEdit = _editor.graph_edit
	var original := graph.get_children()
	_editor.edits.create_brick_at("Executor", Vector2(40, 60))
	var added := []
	for child in graph.get_children():
		if child is BrickNode and child not in original:
			added.append(child.brick_type)
	assert_eq(added, [expected], "Shift+A creates one motion executor matching the host")
	await _editor.history._perform_undo()

# ---- 6d-6: paste ----

func test_paste_creates_payload_variables_and_one_undo_step():
	var payload := {"bricks": [{"name": "src", "category": "Listener", "brick_type": "Always",
		"properties": {"state_mask": 1}, "position": Vector2.ZERO}], "connections": [],
		"variables": {"local": {"name_pasted": {"type": "String", "value": var_to_str("hi")}}, "global": {}}}
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	await _editor.edits.paste_payload(payload, "Paste")
	var host = _editor.clipboard_variable_node()
	# A String variable: the local-variables panel builds numeric rows with EditorSpinSlider, which is null headless.
	assert_eq(host.get_meta("local_variables", {}).get("name_pasted"), "hi", "the payload variable is created on the host")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")
	assert_eq(payload.bricks[0].properties.state_mask, 1, "the payload is not modified")

# ---- 6d-7: variable renames ----

func test_rename_local_variable_transaction():
	_node("a").properties = {"state_mask": 1, "variable_name": "hp", "scope": "Local"}
	_node("a").brick_type = "Audio Value"
	_node("a").category = "Listener"
	var updated: int = _editor.edits.rename_local_variable("hp", "health")
	assert_eq(updated, 1, "one brick renamed")
	assert_eq(_node("a").properties.get("variable_name"), "health", "open graph updated")

# rename_global_variable: its open-graph part is covered by test_editor_records_seam (Global scope), its scene-file
# rewrite by test_brick_factory_ui; a full project-scene walk here would load demo scenes with missing assets.

# ---- 6d-8: host edits ----

func test_clear_all_bricks():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.clear_all_bricks()
	await get_tree().process_frame
	var bricks := 0
	for child in _editor.graph_edit.get_children():
		if child is GraphNode:
			bricks += 1
	assert_eq(bricks, 0, "every brick removed")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")

func test_rename_runtime():
	var rt: Node = _host.get_node("GDLinkRuntime")
	_editor.edits.rename_runtime(rt, "LogicRT")
	assert_eq(String(rt.name), "LogicRT", "runtime renamed")
	assert_eq(_host.get_meta("logic_brick_runtime_name", ""), "LogicRT", "the name is remembered on the host")

# ---- regressions ----

func _payload_with_state_name() -> Dictionary:
	return {"bricks": [{"name": "src", "category": "Listener", "brick_type": "Always",
		"properties": {"state_mask": 1}, "position": Vector2.ZERO}], "connections": [],
		"states_data": {"0": {"name": "Pasted", "color": "#00ff00"}}}

func _bricks_in_graph() -> int:
	var n := 0
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and not String(child.name).begins_with("StateHeader"):
			n += 1
	return n

# Blocker 1: a paste carrying a State name is ONE undo step, and one Undo restores bricks and the name.
func test_named_state_paste_is_one_undo_step():
	_editor.state_panel.set_active_edit_state(0)
	var bricks_before := _bricks_in_graph()
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	await _editor.edits.paste_payload(_payload_with_state_name(), "Paste")
	assert_eq(_editor._editing_node.get_meta("state_names", {}).get(0), "Pasted", "the State name is applied")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "the whole paste is one undo step")
	await _editor.history._perform_undo()
	for frame in range(10):
		await get_tree().process_frame
	assert_eq(_bricks_in_graph(), bricks_before, "one Undo removes the pasted brick")
	assert_false(_editor._editing_node.get_meta("state_names", {}).has(0), "and the pasted State name")

func _second_host(host_name: String) -> Node2D:
	var h := Node2D.new()
	h.name = host_name
	add_child_autofree(h)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	h.add_child(rt)
	PersistenceManager.new().save_bricks(h, [_brick("only", "Always", "Listener", 0.0)], [], "in_place")
	return h

# Blocker 2: switching graphs right after a paste starts. Since 2.0.0-beta1 B4 a paste no longer waits frames: it
# finishes on the graph it started on before the switch, so the other graph is never aligned, saved or given an undo
# step, and the paste is one undo step on its own graph. A -> B and A -> B -> A.
func test_target_switch_during_paste():
	var builder := _second_host("Builder")
	# Baseline: what opening Builder alone does to its stored graph (the editor normalises layout on load / save).
	_editor.set_selected_object(builder)
	for frame in range(20):
		await get_tree().process_frame
	var b_baseline := var_to_str(PersistenceManager.read_graph(builder))
	var b_steps: int = _editor.current_undo_manager.get_history_size()
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame
	# A -> B: start a paste on A, switch to Builder while it awaits. The paste's alignment callback is instrumented
	# (as in the reported case): it must never run while another graph is being edited.
	var align_targets := []
	_editor.edits._align_columns = func(): align_targets.append(_editor._editing_node)
	_editor.edits.paste_payload(_payload_with_state_name(), "Paste")
	_editor.set_selected_object(builder)
	for frame in range(30):
		await get_tree().process_frame
	assert_eq(var_to_str(PersistenceManager.read_graph(builder)), b_baseline, "A -> B: Builder gets nothing from the paste")
	assert_eq(_editor.current_undo_manager.get_history_size(), b_steps, "A -> B: no undo step on Builder")
	assert_eq(_bricks_in_graph(), 1, "A -> B: Builder shows only its own brick")
	assert_false(align_targets.has(builder), "A -> B: the paste never aligned Builder")
	# A -> B -> A: the paste finishes on A before the switches, as one undo step.
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame
	var a_steps: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.paste_payload(_payload_with_state_name(), "Paste")
	_editor.set_selected_object(builder)
	_editor.set_selected_object(_host)
	for frame in range(30):
		await get_tree().process_frame
	assert_eq(_editor.current_undo_manager.get_history_size(), a_steps + 1, "A -> B -> A: the paste finished on A as one undo step")
