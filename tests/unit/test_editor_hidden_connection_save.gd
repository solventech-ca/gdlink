@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## A visible-State snapshot must never replace the complete graph.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")


func _brick(id: String, kind: String, category: String, state_mask: int, x: float) -> Dictionary:
	return {
		"name": StringName(id),
		"brick_name": id,
		"brick_type": kind,
		"category": category,
		"dimension": "2D",
		"position": Vector2(x, 100.0),
		"size": Vector2(520.0, 48.0),
		"properties": {"state_mask": state_mask},
		"enabled": true,
		"expanded": false,
		"user_hidden": false,
		"brick_color": null,
	}


func _edge(from_id: String, to_id: String) -> Dictionary:
	return {"from_brick": StringName(from_id), "from_port": 0, "to_brick": StringName(to_id), "to_port": 0}


func _edge_keys(connections: Array) -> Array[String]:
	var keys: Array[String] = []
	for connection in connections:
		keys.append("%s->%s" % [connection.get("from_brick", ""), connection.get("to_brick", "")])
	keys.sort()
	return keys


func test_hidden_state_edges_cannot_be_lost_on_scene_save() -> void:
	var host := Node2D.new()
	host.name = "PrefabHost"
	add_child(host)
	var bricks: Array = [
		_brick("s0_always", "Always", "Listener", 1, 0.0),
		_brick("s0_and", "AND", "Gate", 1, 670.0),
		_brick("s0_print", "PRINT", "Executor", 1, 1340.0),
		_brick("s1_always", "Always", "Listener", 2, 0.0),
		_brick("s1_and", "AND", "Gate", 2, 670.0),
		_brick("s1_print", "PRINT", "Executor", 2, 1340.0),
	]
	var expected: Array = [
		_edge("s0_always", "s0_and"), _edge("s0_and", "s0_print"),
		_edge("s1_always", "s1_and"), _edge("s1_and", "s1_print"),
	]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, expected, "side_by_side")
	# A prefab can contain a node with the runtime's name that is not a runtime (a plain Node).
	# GDLink 2.0 (step 5e, no 1.x compatibility): the editor leaves it alone, warns, and adds a real
	# GDLinkRuntime node, so the host is valid before the graph is saved.
	var runtime_host := Node.new()
	runtime_host.name = "GDLinkRuntime"
	host.add_child(runtime_host)
	runtime_host.owner = host

	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	assert_null(editor.loading_brick_object, "Fixture graph should finish loading")
	assert_eq(_runtimes(host).size(), 1, "Invalid prefab runtime host should get a native GDLinkRuntime")
	for rt in _runtimes(host):
		rt.owner = host  # the editor owns it to the edited scene root; there is none in a headless test
	for e in get_errors():
		if e.contains_text("is a plain Node, not a GDLinkRuntime"):
			e.handled = true
	editor._on_visible_states_changed(1)
	assert_eq(editor.state_view.hidden_connections.size(), 2, "State 1 edges should be in the hidden cache")
	var complete_snapshot: Array = editor.history._serialize_connections()
	assert_eq(complete_snapshot.size(), 4, "Undo snapshot must include other-State edges")

	# Model the reported failure boundary: hidden edges are absent from
	# the editor cache when Ctrl+S flushes a visible-State graph. The save must
	# preserve/reject this incomplete snapshot rather than overwrite good metadata.
	editor.state_view.hidden_connections.clear()
	editor.flush_for_scene_save()
	var after: Dictionary = persistence.load_bricks(host)
	assert_eq(_edge_keys(after.get("connections", [])), _edge_keys(expected), "Ctrl+S must not erase the other State's edges")
	var packed := PackedScene.new()
	assert_eq(packed.pack(host), OK, "Fixture prefab should pack")
	var scene_path := "user://gut_bug209_prefab_roundtrip.tscn"
	assert_eq(ResourceSaver.save(packed, scene_path), OK, "Fixture prefab should save")
	var reopened_scene := load(scene_path) as PackedScene
	assert_not_null(reopened_scene, "Saved prefab should reopen")
	if reopened_scene:
		var reopened_host := reopened_scene.instantiate()
		var reopened_data: Dictionary = persistence.load_bricks(reopened_host)
		assert_eq(_edge_keys(reopened_data.get("connections", [])), _edge_keys(expected), "Other-State edges must survive close/reopen")
		assert_eq(_runtimes(reopened_host).size(), 1, "Reopened prefab runtime host should remain valid")
		reopened_host.free()

	# The safety merge must not turn a deliberate user disconnect into an edge
	# that returns on the next save.
	editor._on_disconnection_request("s0_always", 0, "s0_and", 0)
	editor.flush_for_scene_save()
	var after_delete: Dictionary = persistence.load_bricks(host)
	var expected_after_delete: Array = expected.slice(1)
	assert_eq(_edge_keys(after_delete.get("connections", [])), _edge_keys(expected_after_delete), "Explicit disconnection must persist")
	editor.history._apply_connections(complete_snapshot)
	editor._on_visible_states_changed(1)
	editor.flush_for_scene_save()
	var after_undo: Dictionary = persistence.load_bricks(host)
	assert_eq(_edge_keys(after_undo.get("connections", [])), _edge_keys(expected), "Undo must restore the complete State graph")

	editor.queue_free()
	host.queue_free()


# A scene twice gained a full copy of an instanced prefab's graph - with the instance
# selected, every scene save (F5 included) re-serialised the untouched graph onto it, and the scene stored it as an
# override that hid every later change to the prefab. A scene save without an edit must leave the node's data alone.
func test_scene_save_without_an_edit_leaves_the_graph_untouched() -> void:
	var host := Node2D.new()
	host.name = "UntouchedHost"
	add_child(host)
	var bricks: Array = [_brick("u_always", "Always", "Listener", 1, 0.0), _brick("u_and", "AND", "Gate", 1, 670.0),
		_brick("u_print", "PRINT", "Executor", 1, 1340.0)]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, [_edge("u_always", "u_and"), _edge("u_and", "u_print")], "side_by_side")
	var stored: Dictionary = (load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(host) as Dictionary).duplicate(true)
	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	editor.flush_for_scene_save()
	var after: Dictionary = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(host)
	assert_eq(var_to_str(after), var_to_str(stored), "an untouched graph is not rewritten by a scene save")
	editor.queue_free()
	host.queue_free()



func _runtimes(host: Node) -> Array:
	return host.get_children().filter(func(c): return c.get_class() == "GDLinkRuntime")


# 7d: opening a graph must not widen a Listener's State mask to its Gate's (that changed game behaviour on open).
func test_open_keeps_listener_state_mask_narrower_than_its_gate() -> void:
	var host := Node2D.new()
	host.name = "NarrowListenerHost"
	add_child(host)
	var bricks: Array = [_brick("n_always", "Always", "Listener", 1, 0.0), _brick("n_and", "AND", "Gate", 3, 670.0),
		_brick("n_print", "PRINT", "Executor", 3, 1340.0)]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, [_edge("n_always", "n_and"), _edge("n_and", "n_print")], "side_by_side")
	var stored: Dictionary = (PersistenceManager.read_graph(host) as Dictionary).duplicate(true)
	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	var listener: BrickNode = editor.graph_edit.get_node_or_null("n_always")
	assert_not_null(listener, "the Listener brick is on the graph")
	if listener:
		assert_eq(int(listener.properties.get("state_mask", 0)), 1, "the Listener keeps State 1 only")
	assert_false(editor._node_dirty, "opening the graph is not an edit")
	editor.flush_for_scene_save()
	assert_eq(var_to_str(PersistenceManager.read_graph(host)), var_to_str(stored), "the stored graph is unchanged")
	editor.queue_free()
	host.queue_free()


func _stored_keys(host: Node) -> Array:
	var out := []
	for c in PersistenceManager.read_graph(host).get("connections", []):
		out.append("%s->%s" % [c.get("from_brick", ""), c.get("to_brick", "")])
	return out


# Round trip on a large game: the runtime fires a gate's outputs in saved order, so open + save + reopen keeps
# the stored edge order in both State views and with another State shown (hidden edges).
func test_save_keeps_stored_edge_order_in_both_views() -> void:
	var host := Node2D.new()
	host.name = "EdgeOrderHost"
	add_child(host)
	var bricks: Array = [
		_brick("o_always", "Always", "Listener", 3, 0.0), _brick("o_and", "AND", "Gate", 3, 670.0),
		_brick("o_air", "PRINT", "Executor", 2, 1340.0), _brick("o_walk", "PRINT", "Executor", 1, 1340.0),
		_brick("o_both", "PRINT", "Executor", 3, 1340.0),
	]
	# Stored order on purpose: the Air-only output first, then Walk, then both.
	var edges: Array = [_edge("o_always", "o_and"), _edge("o_and", "o_air"), _edge("o_and", "o_walk"), _edge("o_and", "o_both")]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, edges, "side_by_side")
	var expected := _stored_keys(host)
	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), expected, "side-by-side save keeps the stored order")
	editor._on_view_mode_toggled(false)
	await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), expected, "in-place save keeps the stored order")
	editor._on_visible_states_changed(1)  # State 1 only: the Air edge is hidden
	await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), expected, "a save with another State hidden keeps the stored order")
	editor._on_view_mode_toggled(true)
	editor.set_selected_object(null)
	for frame in range(5):
		await get_tree().process_frame
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), expected, "reopen + save keeps the stored order")
	editor.queue_free()
	host.queue_free()


# Saved edge order is runtime semantics, so undo / redo across a save restores it: a gate output
# disconnected, saved and undone returns to its stored firing position, not the end.
func test_undo_across_a_save_restores_edge_order() -> void:
	var host := Node2D.new()
	host.name = "UndoOrderHost"
	add_child(host)
	var bricks: Array = [
		_brick("u_always", "Always", "Listener", 1, 0.0), _brick("u_and", "AND", "Gate", 1, 670.0),
		_brick("u_first", "PRINT", "Executor", 1, 1340.0), _brick("u_second", "PRINT", "Executor", 1, 1340.0),
		_brick("u_third", "PRINT", "Executor", 1, 1340.0),
	]
	var edges: Array = [_edge("u_always", "u_and"), _edge("u_and", "u_first"), _edge("u_and", "u_second"), _edge("u_and", "u_third")]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, edges, "side_by_side")
	var expected := _stored_keys(host)
	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	editor._on_disconnection_request("u_and", 0, "u_first", 0)
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), ["u_always->u_and", "u_and->u_second", "u_and->u_third"], "disconnect + save drops the edge")
	await editor.history._perform_undo()
	for frame in range(5):
		await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), expected, "undo after the save puts the edge back in its stored place")
	await editor.history._perform_redo()
	for frame in range(5):
		await get_tree().process_frame
	editor.save_bricks(true)
	assert_eq(_stored_keys(host), ["u_always->u_and", "u_and->u_second", "u_and->u_third"], "redo removes it again")
	await editor.history._perform_undo()
	for frame in range(5):
		await get_tree().process_frame
	assert_eq(_stored_keys(host), expected, "a second undo restores the order again")
	editor.queue_free()
	host.queue_free()


# Round trip on a large game: on big graphs a brick resize during the (multi-second) load hit a 2 s wall-clock timeout,
# force-cleared the loading flag and saved a partly built graph. A save request during a load now always waits.
func test_save_request_during_a_slow_load_waits() -> void:
	var host := Node2D.new()
	host.name = "SlowLoadHost"
	add_child(host)
	var bricks: Array = [_brick("w_always", "Always", "Listener", 1, 0.0), _brick("w_and", "AND", "Gate", 1, 670.0),
		_brick("w_print", "PRINT", "Executor", 1, 1340.0)]
	var persistence := PersistenceManager.new()
	persistence.save_bricks(host, bricks, [_edge("w_always", "w_and"), _edge("w_and", "w_print")], "side_by_side")
	var stored: String = var_to_str(PersistenceManager.read_graph(host))
	var editor := LogicBricksEditor.new()
	add_child(editor)
	editor.set_selected_object(host)
	for frame in range(20):
		await get_tree().process_frame
	# Model a load that is still running long after it started, with one brick already gone from the graph.
	editor.loading_brick_object = host
	editor.loading_start_time = Time.get_ticks_msec() - 60000
	editor.graph_edit.get_node("w_print").free()
	editor.save_bricks()
	assert_true(editor.pending_save_after_load, "the save request waits for the load")
	assert_eq(editor.loading_brick_object, host, "the loading flag is not force-cleared")
	assert_eq(var_to_str(PersistenceManager.read_graph(host)), stored, "nothing partial was saved")
	editor.loading_brick_object = null
	editor.pending_save_after_load = false
	editor.queue_free()
	host.queue_free()
