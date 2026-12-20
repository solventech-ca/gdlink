@tool
extends RefCounted

## Menus and modal prompts delegate changes to the editor's graph commands.
var _editor

func _init(editor) -> void:
	_editor = editor

func _add_brick_menu(category: String, button: Button = null):
	if not _editor._editing_node:
		return  # no node selected: nothing to add bricks to
	var data = _editor.brick_factory.get_brick_categories(category)
	# Fallback to flat list if no categories defined
	if data.is_empty():
		data = _editor.brick_factory.get_brick_types(category)

	var popup = _editor.ui_components.create_brick_type_menu(category, data)
	_editor.add_child(popup)

	# Connect recursive handler for submenus
	_connect_menu_recursive(popup, category, popup)

	# Position popup below button if provided, otherwise use mouse position
	if button:
		var button_global_pos = button.get_screen_position()
		var button_size = button.size
		popup.position = button_global_pos + Vector2(0, button_size.y)
		popup.popup()
	else:
		popup.popup(Rect2(DisplayServer.mouse_get_position(), Vector2(200, 0)))

func _connect_menu_recursive(menu: PopupMenu, category: String, root: PopupMenu):
	# id_pressed passes item ID, but get_item_text() takes item INDEX.
	# When separators exist, ID != index. Use get_item_index() to convert.
	menu.id_pressed.connect(func(id):
		var idx = menu.get_item_index(id)
		if idx < 0 or menu.is_item_disabled(idx):
			return
		var brick_type = menu.get_item_metadata(idx)
		if brick_type == null or str(brick_type).is_empty():
			brick_type = menu.get_item_text(idx)
		_editor.edits.create_brick(category, str(brick_type))
		root.queue_free()
	)
	for child in menu.get_children():
		if child is PopupMenu:
			_connect_menu_recursive(child, category, root)

# Apply a color to the selected objects.
## Show color picker dialog for applying color to selection (Frames & Bricks)
func _show_color_picker(_rect: Rect2 = Rect2()):
	var picker = ColorPicker.new()
	picker.color_mode = ColorPicker.MODE_RGB
	picker.picker_shape = ColorPicker.SHAPE_HSV_WHEEL
	picker.can_add_swatches = true
	picker.presets_visible = true
	picker.color = Color.GRAY

	# Try to get existing color from selection if possible
	if not _editor.selected_bricks.is_empty():
		var brick = _editor.selected_bricks[0]
		if brick.brick_color is Color:
			picker.color = brick.brick_color
	elif not _editor.selected_frames.is_empty():
		var idx = _editor.selected_frames[0].get_meta("state_index", -1)
		var existing = _editor.state_lanes._get_state_custom_color(idx)
		if existing.a > 0:
			picker.color = existing

	var dialog = ConfirmationDialog.new()
	dialog.title = "Pick Color"
	# Make it resizable and set min size to fit picker (scaled)
	dialog.min_size = Vector2(300, 450) * _editor.palette.editor_scale

	dialog.add_child(picker)
	_editor.add_child(dialog)

	dialog.confirmed.connect(func():
		var col = picker.color
		_editor.edits.apply_color_to_selection(col)
		dialog.queue_free()
	)

	dialog.canceled.connect(dialog.queue_free)
	dialog.close_requested.connect(dialog.queue_free)

	dialog.popup_centered()
# State Naming Helpers (Required for GraphFrames)
## Show dialog to rename a state (called from context menu or double click)
func _show_rename_dialog(state_index: int):
	var dialog = AcceptDialog.new()
	dialog.title = "Rename State %02d" % state_index
	dialog.dialog_text = "Enter new name for state:"

	var line_edit = LineEdit.new()
	line_edit.text = _editor.state_lanes._get_state_name(state_index)
	line_edit.placeholder_text = "State %02d" % state_index
	line_edit.custom_minimum_size = Vector2(300, 0)

	dialog.add_child(line_edit)
	_editor.add_child(dialog)

	dialog.popup_centered()
	line_edit.grab_focus.call_deferred()  # after the popup has taken focus
	line_edit.select_all()

	var confirm_action = func():
		var new_name = line_edit.text.strip_edges()
		_editor.edits.set_state_name(state_index, new_name)
		dialog.queue_free()

	dialog.confirmed.connect(confirm_action)
	line_edit.text_submitted.connect(func(_text):
		dialog.hide()
		confirm_action.call()
	)
	dialog.close_requested.connect(dialog.queue_free)

func _on_clear_pressed():
	if not _editor.selected_object:
		return
	# Confirmation dialog (view); the clear itself is GraphEditCommands.clear_all_bricks.
	var dialog = ConfirmationDialog.new()
	dialog.dialog_text = "Clear all logic bricks from " + _editor.selected_object.name + "?"
	dialog.confirmed.connect(func():
		_editor.edits.clear_all_bricks()
		dialog.queue_free()
	)
	dialog.canceled.connect(func(): dialog.queue_free())
	_editor.add_child(dialog)
	dialog.popup_centered()

func _on_rename_runtime_pressed():
	if not _editor.selected_object:
		push_warning("GDLink: No object selected")
		return

	# Find runtime by class (not by name, since name may have changed)
	var runtime = null
	for child in _editor.selected_object.get_children():
		if _editor._is_runtime_node(child):
			runtime = child
			break

	if not runtime:
		push_warning("No GDLinkRuntime found on selected object")
		return

	var dialog = AcceptDialog.new()
	dialog.title = "Rename Runtime Node"
	var vbox = VBoxContainer.new()

	var label = Label.new()
	label.text = "Enter a new name for the GDLink runtime node:"
	vbox.add_child(label)

	var input = LineEdit.new()
	input.text = runtime.name
	input.custom_minimum_size.x = 250
	vbox.add_child(input)

	dialog.add_child(vbox)

	dialog.confirmed.connect(func():
		_editor.edits.rename_runtime(runtime, input.text.strip_edges())
		dialog.queue_free()
	)

	_editor.add_child(dialog)
	dialog.popup_centered()
	input.grab_focus()
