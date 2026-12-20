extends "res://addons/gut/test.gd"
## Editor storage (GDLink 2.0 step 3e-4b): scenes store graph 2.0; the editor keeps working on records.
## Save -> stored 2.0 -> reopen gives the same records and state settings; saving unchanged data does not touch the
## node; import takes a stored graph or records.

const PM := preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

func _records() -> Dictionary:
	return {
		"bricks": [
			{"name": &"l", "brick_type": "Delay", "category": "Listener", "enabled": true, "brick_name": "Wait",
				"position": Vector2(10, 20), "size": Vector2(520, 150), "expanded": true, "user_hidden": false,
				"brick_color": null, "properties": {"delay": 12, "duration": 0, "repeat": false, "invert": false, "state_mask": 1}},
			{"name": &"g", "brick_type": "OR", "category": "Gate", "enabled": true, "properties": {"gate_type": "OR", "state_mask": 3}},
			{"name": &"e", "brick_type": "PRINT", "category": "Executor", "enabled": false,
				"properties": {"message": "hi", "message_var_mode": true, "message_var_name": "score", "state_mask": 1}},
		],
		"connections": [{"from_brick": &"l", "to_brick": &"g", "from_port": 0, "to_port": 1},
			{"from_brick": &"g", "to_brick": &"e", "from_port": 0, "to_port": 0}],
		"state_view_mode": "side_by_side", "state_names": {"0": "Idle"}, "state_colors": {}, "active_state_color": "#FF4C4C",
	}

func test_save_stores_graph2_and_reopens_the_same_records():
	var node := Node2D.new()
	add_child_autofree(node)
	assert_true(PM.write_graph(node, _records()), "first save changes the node")
	var stored: Dictionary = node.get_meta("logic_bricks_data")
	assert_eq(stored.format, "gdlink.graph")
	assert_eq(int(stored.version), 2)
	assert_eq(stored.bricks[0].type, "delay")
	assert_eq(stored.bricks[0].props, {"delay": 12}, "only the changed value is stored")
	assert_eq(stored.bricks[0].editor.title, "Wait")
	assert_eq(stored.states.state_names, {"0": "Idle"})
	var back: Dictionary = PM.read_graph(node)
	assert_eq(back.bricks.size(), 3)
	assert_eq(back.bricks[0].brick_type, "Delay")
	assert_eq(back.bricks[0].properties.delay, 12)
	assert_eq(back.bricks[0].properties.repeat, false, "records carry every property again")
	assert_eq(back.bricks[0].brick_name, "Wait")
	assert_eq(back.bricks[0].position, Vector2(10, 20))
	assert_eq(back.bricks[1].properties.state_mask, 3)
	assert_eq(back.bricks[2].enabled, false)
	assert_eq(back.bricks[2].properties.message_var_name, "score", "bindings survive")
	assert_eq(int(back.connections[0].to_port), 1)
	assert_eq(str(back.connections[0].from_brick), "l")
	assert_eq(back.state_view_mode, "side_by_side")
	assert_eq(back.state_names, {"0": "Idle"})

func test_saving_again_does_not_touch_the_node():
	var node := Node2D.new()
	add_child_autofree(node)
	PM.write_graph(node, _records())
	assert_false(PM.write_graph(node, PM.read_graph(node)), "save -> reopen -> save is a no-op (scene stays clean)")
	assert_false(PM.write_graph(node, _records()), "the same records again are a no-op")

func test_import_takes_a_stored_graph_or_records():
	var node := Node2D.new()
	add_child_autofree(node)
	var pm = PM.new()
	assert_true(pm.import_bricks(node, JSON.stringify(_records())), "records")
	assert_eq(node.get_meta("logic_bricks_data").format, "gdlink.graph")
	var other := Node2D.new()
	add_child_autofree(other)
	PM.write_graph(other, _records())
	var stored: Dictionary = other.get_meta("logic_bricks_data")
	var node2 := Node2D.new()
	add_child_autofree(node2)
	assert_true(pm.import_bricks(node2, JSON.stringify(stored)), "stored 2.0 graph")
	assert_eq(PM.read_graph(node2).bricks.size(), 3)

func test_rejects_pre_2_graph():
	var node := Node2D.new()
	add_child_autofree(node)
	var old := {"version": "1.0", "bricks": _records().bricks, "connections": []}
	node.set_meta("logic_bricks_data", old.duplicate(true))
	assert_eq(PM.read_graph(node), {})
	assert_push_error("not in the GDLink 2.0 format")
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	node.add_child(runtime)
	assert_push_error("not in the GDLink 2.0 format (version 1.0)")
	assert_true(runtime.brick_data.is_empty())
	assert_eq(node.get_meta("logic_bricks_data"), old)


## A graph with a brick this build cannot load (e.g. an internal-only brick opened in the public build).
func _graph_with_unknown_brick() -> Dictionary:
	return {
		"format": "gdlink.graph", "version": 2,
		"bricks": [
			{"id": "l", "type": "not_a_registered_brick", "enabled": true, "state_mask": 1, "props": {"delay": 1}},
			{"id": "g", "type": "and", "enabled": true, "state_mask": 1, "props": {}},
			{"id": "e", "type": "print", "enabled": true, "state_mask": 1, "props": {"message": "fixture"}},
		],
		"connections": [{"from": "l", "to": "g", "to_port": 0}, {"from": "g", "to": "e", "to_port": 0}],
		"states": {},
	}

func _stored_ids(node: Node) -> Array:
	var ids := []
	for b in node.get_meta("logic_bricks_data").bricks:
		ids.append(str(b.id))
	ids.sort()
	return ids

func test_editing_a_partly_loaded_graph_keeps_the_bricks_it_could_not_load():
	var node := Node2D.new()
	add_child_autofree(node)
	node.set_meta("logic_bricks_data", _graph_with_unknown_brick())
	var records: Dictionary = PM.read_graph(node)
	assert_eq(records.bricks.size(), 2, "the editor shows only the bricks this build can load")
	records.bricks[1].properties.message = "edited"
	assert_true(PM.write_graph(node, records), "the edit is saved")
	assert_eq(_stored_ids(node), ["e", "g", "l"], "the brick that could not load is still stored")
	var stored: Dictionary = node.get_meta("logic_bricks_data")
	var kept_edge := false
	for c in stored.connections:
		if str(c.from) == "l" and str(c.to) == "g":
			kept_edge = true
	assert_true(kept_edge, "its connection is kept too")
	assert_eq(PM.read_graph(node).bricks[1].properties.message, "edited", "the edit itself is stored")
	assert_false(PM.write_graph(node, PM.read_graph(node)), "save -> reopen -> save stays a no-op")

func test_deleting_the_partner_drops_the_kept_bricks_connection_only():
	var node := Node2D.new()
	add_child_autofree(node)
	node.set_meta("logic_bricks_data", _graph_with_unknown_brick())
	var records: Dictionary = PM.read_graph(node)
	# The user deletes the AND gate the unloadable brick fed.
	var bricks: Array = []
	for b in records.bricks:
		if str(b.name) != "g":
			bricks.append(b)
	records.bricks = bricks
	records.connections = []
	PM.write_graph(node, records)
	assert_eq(_stored_ids(node), ["e", "l"], "the unloadable brick stays; the deleted one is gone")
	assert_eq(node.get_meta("logic_bricks_data").connections.size(), 0, "a connection to a deleted brick is not kept")


func test_unloaded_bricks_lists_what_the_editor_cannot_show():
	var node := Node2D.new()
	add_child_autofree(node)
	node.set_meta("logic_bricks_data", _graph_with_unknown_brick())
	assert_eq(PM.unloaded_bricks(node), [{"id": "l", "type": "not_a_registered_brick"}], "the brick this build cannot load")
	var clean := Node2D.new()
	add_child_autofree(clean)
	assert_eq(PM.unloaded_bricks(clean), [], "a node without logic has none")


func test_editor_tells_the_user_about_bricks_it_cannot_show():
	var host := Node2D.new()
	host.name = "UnloadedHost"
	add_child_autofree(host)
	host.set_meta("logic_bricks_data", _graph_with_unknown_brick())
	var plain := Node2D.new()
	plain.name = "PlainHost"
	add_child_autofree(plain)
	var editor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd").new()
	add_child_autofree(editor)
	editor.set_selected_object(host)
	assert_true(editor.unloaded_notice.visible, "the notice shows")
	assert_string_contains(editor.unloaded_notice.text, "not_a_registered_brick", "and names the type")
	editor.set_selected_object(plain)
	assert_false(editor.unloaded_notice.visible, "another graph without such bricks hides it")
