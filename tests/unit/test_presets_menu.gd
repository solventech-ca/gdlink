@tool
extends GutTest

## GDLink 2.0 step 6c-3: PresetsMenu (the Presets toolbar menu split out of logic_bricks_editor.gd). The menu builds
## from the library, and inserting a preset goes through the editor paste command (one undo step, payload untouched).

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const PresetsMenu = preload("res://addons/gdlink/editor/clipboard/presets_menu.gd")

var _editor
var _host: Node2D

func before_each():
	_host = Node2D.new()
	_host.name = "PresetHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame

func after_each():
	_editor.queue_free()
	_host.queue_free()
	await get_tree().process_frame

func _graph_bricks() -> int:
	var n := 0
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and not String(child.name).begins_with("StateHeader"):
			n += 1
	return n

func test_menu_is_built_by_the_view():
	assert_true(_editor.presets is PresetsMenu, "the editor owns a PresetsMenu")
	var button: MenuButton = _editor.presets._make_preset_menu_button()
	add_child_autofree(button)
	assert_eq(String(button.name), "PresetsButton", "toolbar button name kept")
	_editor.presets._preset_menu_button = button
	_editor.presets._rebuild_preset_menu()
	assert_gt(button.get_popup().item_count, 0, "the menu lists entries / actions")

func test_insert_goes_through_the_editor_paste():
	var entry := {"name": "Pair", "path": "test", "payload": {
		"bricks": [
			{"name": "pa", "category": "Listener", "brick_type": "Always", "properties": {"state_mask": 1}, "position": Vector2(0, 0)},
			{"name": "pg", "category": "Gate", "brick_type": "AND", "properties": {"state_mask": 1}, "position": Vector2(670, 0)}],
		"connections": [{"from_brick": "pa", "from_port": 0, "to_brick": "pg", "to_port": 0}]}}
	var before := var_to_str(entry)
	await _editor.presets._insert_preset.call(entry)
	assert_eq(_graph_bricks(), 2, "the preset's bricks are pasted")
	assert_eq(var_to_str(entry), before, "the preset entry is not modified")
	assert_true(_editor.current_undo_manager.can_undo(), "one undo step")
	assert_false(_editor._is_pasting, "the paste guard is released")
