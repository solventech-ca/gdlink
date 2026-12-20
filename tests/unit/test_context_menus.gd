@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## GDLink 2.0 step 6c-6: ContextMenus (graph context menus split out of logic_bricks_editor.gd). Items and ids are the
## ones the editor built before the split; each choice reaches the right editor command, deferred.

const ContextMenus = preload("res://addons/gdlink/editor/context_menus.gd")
const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")

var _calls: Array = []
var _parent: Control

func before_each():
	_calls = []
	_parent = Control.new()
	add_child_autofree(_parent)

func _cmds() -> Dictionary:
	var out := {}
	for key in ["copy", "paste", "delete_frames", "delete_bricks"]:
		out[key] = func(): _calls.append([key])
	for key in ["add_to_presets", "color", "rename_state", "copy_executor_id", "modify_state", "add_brick_menu"]:
		out[key] = func(a): _calls.append([key, a])
	out["create_brick"] = func(a, b): _calls.append(["create_brick", a, b])
	return out

func _menus():
	var m = ContextMenus.new()
	m.setup(func(): return _parent, _cmds())
	return m

func _items(menu: PopupMenu) -> Array:
	var out := []
	for i in menu.item_count:
		out.append("---" if menu.is_item_separator(i) else "%s=%d" % [menu.get_item_text(i), menu.get_item_id(i)])
	return out

func _pick(menu: PopupMenu, id: int) -> void:
	menu.id_pressed.emit(id)

func test_frame_menu():
	var frame := GraphFrame.new()
	frame.set_meta("state_index", 3)
	add_child_autofree(frame)
	var menu: PopupMenu = _menus().show_frame_menu(frame)
	assert_eq(_items(menu), ["Copy=20", "Paste=21", "Add State to Presets...=26", "---", "Apply Color...=30", "---",
		"Rename State=10", "---", "Delete Frame=40"], "frame menu items")
	for id in [10, 20, 21, 26, 30, 40]:
		_pick(menu, id)
	await get_tree().process_frame
	assert_eq(_calls, [["rename_state", 3], ["copy"], ["paste"], ["add_to_presets", frame], ["color", Rect2()], ["delete_frames"]],
		"frame menu commands, deferred, in order")

func test_brick_menu_executor_has_copy_id():
	var brick := BrickNode.new()
	brick.category = "Executor"
	add_child_autofree(brick)
	var menu: PopupMenu = _menus().show_brick_menu(brick)
	assert_eq(_items(menu), ["Copy=20", "Paste=21", "Copy Executor ID=25", "Add to Presets...=26", "---",
		"Apply Color...=30", "---", "Delete Brick=40"], "executor brick menu items")
	_pick(menu, 25)
	_pick(menu, 40)
	await get_tree().process_frame
	assert_eq(_calls, [["copy_executor_id", brick], ["delete_bricks"]], "brick menu commands")
	var listener := BrickNode.new()
	listener.category = "Listener"
	add_child_autofree(listener)
	assert_false("Copy Executor ID=25" in _items(_menus().show_brick_menu(listener)), "no executor id item on a listener")

func test_background_menu_by_selection():
	var empty: PopupMenu = _menus().show_background_menu(Vector2(5, 6), false, false, 0)
	assert_eq(_items(empty), ["---", "Paste=21"], "nothing selected: paste only")
	var full: PopupMenu = _menus().show_background_menu(Vector2(5, 6), true, true, 2)
	assert_eq(_items(full), ["---", "Copy=20", "Paste=21", "Add Selection to Presets...=26", "---", "Apply Color...=30",
		"Assign Selected to State 2 (edit state)=10", "Add Selected to State 2 (Keep Others)=11",
		"Remove Selected from State 2=12"], "bricks selected: State items target the edit state")
	var frames_only: PopupMenu = _menus().show_background_menu(Vector2(), true, false, 1)
	assert_false("Assign Selected to State 1 (edit state)=10" in _items(frames_only), "no State items without selected bricks")
	for id in [10, 11, 12, 26]:
		_pick(full, id)
	await get_tree().process_frame
	assert_eq(_calls, [["modify_state", "SET"], ["modify_state", "ADD"], ["modify_state", "REMOVE"], ["add_to_presets", null]],
		"background menu commands")

func test_add_menu():
	var menu: PopupMenu = _menus().show_add_menu()
	assert_eq(_items(menu), ["Add Listener=0", "Add Gate=1", "Add Executor=2"], "Shift+A items")
	_pick(menu, 1)
	await get_tree().process_frame
	assert_eq(_calls, [["add_brick_menu", "Gate"]], "opens the brick-type menu for the category")

func test_editor_wires_context_menus():
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	await get_tree().process_frame
	assert_true(editor.context_menus is ContextMenus, "the editor owns ContextMenus")
	for key in ["copy", "paste", "add_to_presets", "color", "rename_state", "delete_frames", "delete_bricks",
			"copy_executor_id", "create_brick", "modify_state", "add_brick_menu"]:
		assert_true(editor.context_menus._cmd.has(key) and editor.context_menus._cmd[key].is_valid(), "command %s wired" % key)
