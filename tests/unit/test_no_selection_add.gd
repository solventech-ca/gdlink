@tool
extends GutTest

## With no node selected there is no graph to save into: bricks added then vanished on the next selection.
## Adding is refused, the add controls are greyed out and a hint says to select a node.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")

func _brick_count(editor) -> int:
	var count := 0
	for child in editor.graph_edit.get_children():
		if child is GraphNode:
			count += 1
	return count

func _add_buttons(editor) -> Array:
	var overlay: Node = editor.graph_edit.get_parent()
	var add_toolbar: Node = overlay.get_node("AddBrickToolbar")
	var buttons := []
	for button_name in editor.ADD_CONTROL_NAMES:
		buttons.append(add_toolbar.get_node(button_name))
	return buttons

func _new_editor():
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	for frame in range(5):
		await get_tree().process_frame
	return editor

func test_no_selection_refuses_adding_and_greys_out():
	var editor = await _new_editor()
	assert_null(editor._editing_node, "nothing is selected")
	await editor.edits.create_brick("Listener", "Always")
	editor.edits.create_brick_at("Gate", Vector2.ZERO)
	assert_eq(_brick_count(editor), 0, "no brick is added with nothing to add it to")
	for button in _add_buttons(editor):
		assert_true(button.disabled, "%s is greyed out" % button.name)
	var hint: Label = editor.graph_edit.get_parent().get_node("NoSelectionHint")
	assert_true(hint.visible, "the hint says to select a node")

func test_selecting_a_node_enables_adding():
	var editor = await _new_editor()
	var host := Node2D.new()
	host.name = "NoSelectionHost"
	add_child_autofree(host)
	editor.set_selected_object(host)
	for frame in range(5):
		await get_tree().process_frame
	for button in _add_buttons(editor):
		assert_false(button.disabled, "%s is enabled" % button.name)
	assert_false(editor.graph_edit.get_parent().get_node("NoSelectionHint").visible, "the hint is hidden")
	await editor.edits.create_brick("Listener", "Always")
	assert_eq(_brick_count(editor), 1, "the brick is added to the selected node's graph")
