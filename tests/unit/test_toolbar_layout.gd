@tool
extends GutTest

## GDLink 2.0 step 6c-5: the editor toolbar must keep its exact layout and wiring when its construction moves out of
## logic_bricks_editor.gd. The expected value was recorded headless at 6511a42 (before the move): every toolbar child in
## order with its class and the number of pressed / toggled / item_selected connections.
## Deliberate change since (6d-1): the hidden, never-shown "Test All" button and its separator were removed; the
## create-every-brick smoke check is test_editor_create_every_brick.gd.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")

static func toolbar_signature(editor: Node) -> Array:
	var toolbar: Node = editor.get_node_or_null("MainVBox/MainToolbar")
	var rows := []
	if toolbar == null:
		return rows
	for child in toolbar.get_children():
		var conns := 0
		for sig in ["pressed", "toggled", "item_selected"]:
			if child.has_signal(sig):
				conns += child.get_signal_connection_list(sig).size()
		var node_name := String(child.name)
		if node_name.begins_with("@"):
			node_name = "@auto"  # engine-generated names carry a process-wide counter
		rows.append("%s:%s:%d:%s" % [node_name, child.get_class(), conns, str(child.visible)])
	return rows

const EXPECTED_PATH := "res://tests/unit/fixtures/toolbar_signature_6511a42.txt"

func test_toolbar_layout_unchanged():
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	for frame in range(5):
		await get_tree().process_frame
	var rows := toolbar_signature(editor)
	assert_gt(rows.size(), 8, "toolbar built")
	assert_true(FileAccess.file_exists(EXPECTED_PATH), "baseline fixture present (recorded at 6511a42)")
	var expected := FileAccess.get_file_as_string(EXPECTED_PATH).split("\n")
	assert_eq("\n".join(rows), "\n".join(expected), "toolbar children, order, class, connections and visibility unchanged")
