@tool
extends GutTest

## GDLink 2.0 step 6d-1: the "create one of every brick type" smoke check, moved out of the shipped editor (it was the
## hidden, never-shown "Test All" toolbar button). Every BrickFactory type is created through the factory into a real
## editor graph, wired like a new brick, laid out and saved; the saved graph must hold every one of them.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

func test_every_brick_type_is_created_and_saved():
	var host := Node2D.new()
	host.name = "EveryBrickHost"
	add_child_autofree(host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	host.add_child(rt)
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	editor.set_selected_object(host)
	for frame in range(10):
		await get_tree().process_frame
	var failed := []
	var created := 0
	for category in editor.brick_factory.brick_types:
		for brick_type in editor.brick_factory.brick_types[category]:
			if str(brick_type).begins_with("---"):
				continue  # menu separator, not a brick type
			var brick = editor.brick_factory.create_brick({"category": category, "brick_type": brick_type,
				"position": Vector2.ZERO, "properties": {"state_mask": 1}}, editor.graph_edit)
			if brick == null:
				failed.append("%s/%s" % [category, brick_type])
				continue
			editor._connect_property_signals(brick)
			created += 1
	for frame in range(3):
		await get_tree().process_frame
	editor.state_lanes._layout_side_by_side()
	editor.save_bricks(true)
	for e in get_errors():
		if e.contains_text("Defaulting") or e.contains_text("Stripped"):
			e.handled = true
	assert_eq(failed, [], "every BrickFactory type has a registry schema and is created")
	assert_gt(created, 60, "the catalogue is exercised (%d types)" % created)
	# A host with no graph yet is edited through its GDLinkRuntime child (the editor metadata target).
	assert_eq(PersistenceManager.read_graph(editor._editing_node).get("bricks", []).size(), created, "every created brick is saved")
