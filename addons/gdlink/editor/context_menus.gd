@tool
extends RefCounted
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## The graph context menus.
## Builds the frame, brick, background and Shift+A add menus, and turns a choice
## into a deferred editor command (copy, paste, presets, color, rename State, delete, State mask, new brick, add menu).
## It never edits the graph itself; every command is passed to setup(). Menus are children of the editor panel and free
## themselves when hidden.

var _parent_p: Callable
var _cmd: Dictionary = {}

func setup(parent_provider: Callable, commands: Dictionary) -> void:
	_parent_p = parent_provider
	_cmd = commands

func _new_menu(menu_name: String) -> PopupMenu:
	var menu := PopupMenu.new()
	menu.name = menu_name
	_parent_p.call().add_child(menu)
	return menu

func _popup_at_mouse(menu: PopupMenu) -> void:
	menu.popup(Rect2(DisplayServer.mouse_get_position(), Vector2(120, 0)))

## Right-click on a State frame.
func show_frame_menu(frame: GraphFrame) -> PopupMenu:
	var menu := _new_menu("FrameContextMenu")
	menu.add_item("Copy", 20)
	menu.add_item("Paste", 21)
	menu.add_item("Add State to Presets...", 26)
	menu.add_separator()
	menu.add_item("Apply Color...", 30)
	menu.add_separator()
	menu.add_item("Rename State", 10)
	menu.add_separator()
	menu.add_item("Delete Frame", 40)
	menu.id_pressed.connect(func(id):
		match id:
			10: _cmd.rename_state.call_deferred(frame.get_meta("state_index", 0))
			20: _cmd.copy.call_deferred()
			21: _cmd.paste.call_deferred()
			26: _cmd.add_to_presets.call_deferred(frame)
			30: _cmd.color.call_deferred(Rect2())
			40: _cmd.delete_frames.call_deferred()
	)
	menu.popup_hide.connect(menu.queue_free)
	_popup_at_mouse(menu)
	return menu

## Right-click on a brick.
func show_brick_menu(brick: BrickNode) -> PopupMenu:
	var menu := _new_menu("BrickContextMenu")
	menu.add_item("Copy", 20)
	menu.add_item("Paste", 21)
	if brick.category == "Executor":
		menu.add_item("Copy Executor ID", 25)
	menu.add_item("Add to Presets...", 26)
	menu.add_separator()
	menu.add_item("Apply Color...", 30)
	menu.add_separator()
	menu.add_item("Delete Brick", 40)
	menu.id_pressed.connect(func(id):
		match id:
			20: _cmd.copy.call_deferred()
			21: _cmd.paste.call_deferred()
			25: _cmd.copy_executor_id.call_deferred(brick)
			26: _cmd.add_to_presets.call_deferred(brick)
			30: _cmd.color.call_deferred(Rect2())
			40: _cmd.delete_bricks.call_deferred()
	)
	menu.popup_hide.connect(menu.queue_free)
	_popup_at_mouse(menu)
	return menu

## Right-click on the graph background. has_selection: bricks or frames are selected; state_mask_items: bricks are
## selected (the State items target edit_state, the ACTIVE EDIT STATE, the layer new bricks go to).
## The menu pops up first and its items are added after.
func show_background_menu(graph_pos: Vector2, has_selection: bool, state_mask_items: bool,
		edit_state: int) -> PopupMenu:
	var menu := _new_menu("ContextMenu")
	_popup_at_mouse(menu)
	menu.add_separator()
	if has_selection:
		menu.add_item("Copy", 20)
	menu.add_item("Paste", 21)  # always (the system clipboard may hold a payload)
	if has_selection:
		menu.add_item("Add Selection to Presets...", 26)
	if has_selection:
		menu.add_separator()
		menu.add_item("Apply Color...", 30)
		if state_mask_items:
			menu.add_item("Assign Selected to State %d (edit state)" % edit_state, 10)
			menu.add_item("Add Selected to State %d (Keep Others)" % edit_state, 11)
			menu.add_item("Remove Selected from State %d" % edit_state, 12)
	menu.id_pressed.connect(func(id):
		match id:
			0: _cmd.create_brick.call_deferred("Listener", graph_pos)
			1: _cmd.create_brick.call_deferred("Gate", graph_pos)
			2: _cmd.create_brick.call_deferred("Executor", graph_pos)
			10: _cmd.modify_state.call_deferred("SET")
			11: _cmd.modify_state.call_deferred("ADD")
			12: _cmd.modify_state.call_deferred("REMOVE")
			26: _cmd.add_to_presets.call_deferred(null)
			20: _cmd.copy.call_deferred()
			21: _cmd.paste.call_deferred()
			30: _cmd.color.call_deferred(Rect2())
	)
	menu.popup_hide.connect(menu.queue_free)
	return menu

## Shift+A: category first, then the brick-type menu.
func show_add_menu() -> PopupMenu:
	var menu := _new_menu("AddMenu")
	menu.add_item("Add Listener", 0)
	menu.add_item("Add Gate", 1)
	menu.add_item("Add Executor", 2)
	menu.id_pressed.connect(func(id):
		menu.queue_free()
		match id:
			0: _cmd.add_brick_menu.call_deferred("Listener")
			1: _cmd.add_brick_menu.call_deferred("Gate")
			2: _cmd.add_brick_menu.call_deferred("Executor")
	)
	menu.popup_hide.connect(menu.queue_free)
	_popup_at_mouse(menu)
	return menu
