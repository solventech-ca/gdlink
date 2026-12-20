@tool
extends RefCounted

## Handles shortcuts and graph and frame clicks. The host receives Godot's input events.
const StateLanesView = preload("res://addons/gdlink/editor/states/state_lanes_view.gd")
const ConnectionInput = preload("res://addons/gdlink/editor/graph/connection_input.gd")
var _editor

func _init(editor) -> void:
	_editor = editor

func handle_input(event: InputEvent) -> void:
	# Handle keyboard shortcuts
	# Only capture shortcuts when GDLink panel actually has focus.
	# Previously used _input to intercept before editor, but this stole Ctrl+Z/C/V
	# from the entire editor (Script Editor, Scene Tree, etc.)
	if not _editor.visible or not _editor.is_visible_in_tree():
		return  # Don't handle input when panel is hidden

	if event is InputEventKey and event.pressed and not event.echo:
		# A focused text input handles its own key events.
		# Without this check, Delete/Backspace/Ctrl+Z/C/V get intercepted before
		# reaching LineEdit or SpinBox controls inside bricks.
		var focus_owner = _editor.get_viewport().gui_get_focus_owner()
		if focus_owner is LineEdit or focus_owner is TextEdit or focus_owner is SpinBox or focus_owner is EditorSpinSlider:
			return

		# Only intercept shortcuts when focus is within our panel.
		# This prevents stealing Ctrl+Z/C/V from the rest of the Godot editor.
		# Exception: for Ctrl+Z/Y, also allow when there is a PENDING debounced property
		# change (an undo step is waiting), meaning the user just changed a GDLink
		# property and hasn't released the change yet. ColorPicker popups temporarily steal
		# focus; _is_panel_focused() returns false during/after popup interaction.
		# This only applies during the 0.5s debounce window — after that it clears.
		var is_undo_redo = event.keycode == KEY_Z or event.keycode == KEY_Y
		if not _editor._is_panel_focused():
			if not (is_undo_redo and _editor.property_edits.has_pending_change()):
				return

		# Use ctrl_pressed on Windows/Linux, meta_pressed (Command) on macOS
		var is_ctrl_cmd = event.ctrl_pressed or event.meta_pressed

		# Delete/Backspace: Delete selected bricks
		if event.keycode == KEY_DELETE or event.keycode == KEY_BACKSPACE:
			if not is_ctrl_cmd:  # Plain delete/backspace only
				var handled = false

				if not _editor.selected_bricks.is_empty():
					_editor.edits.delete_selected_bricks()
					handled = true

				if not _editor.selected_frames.is_empty():
					_editor.edits.delete_selected_frames()
					handled = true

				if handled:
					_editor.get_viewport().set_input_as_handled()
				return

		if event.keycode == KEY_V and not is_ctrl_cmd and not event.alt_pressed and not event.shift_pressed:
			_editor._on_vars_pressed()
			_editor.get_viewport().set_input_as_handled()
			return

		if is_ctrl_cmd and not event.alt_pressed:  # Alt+Ctrl combinations reserved for editor
			# Ctrl+Z = Undo | Ctrl+Shift+Z = Redo | Ctrl+Y = Redo (alternative)
			if event.keycode == KEY_Z:
				if event.shift_pressed:
					_editor.history._perform_redo()
				else:
					_editor.history._perform_undo()
				_editor.get_viewport().set_input_as_handled()
			elif event.keycode == KEY_Y:
				_editor.history._perform_redo()
				_editor.get_viewport().set_input_as_handled()
			# Ctrl+C: Copy selected bricks
			elif event.keycode == KEY_C:
				_editor._on_copy_pressed()
				_editor.get_viewport().set_input_as_handled()
			# Ctrl+V: Paste bricks
			elif event.keycode == KEY_V:
				_editor._on_paste_pressed()
				_editor.get_viewport().set_input_as_handled()
			# The editor's other Ctrl shortcuts act on the scene tree; while the graph has focus they act on bricks
			# instead, so nothing lands in Godot's dialogs (Ctrl+A would open Create New Node).
			elif event.keycode == KEY_A:
				if event.shift_pressed:
					_editor.context_menus.show_add_menu()
				else:
					_editor._select_all_visible_bricks()
				_editor.get_viewport().set_input_as_handled()
			elif event.keycode == KEY_X:
				if not _editor.selected_bricks.is_empty():
					_editor._on_copy_pressed()
					_editor.edits.delete_selected_bricks()
				_editor.get_viewport().set_input_as_handled()
			elif event.keycode == KEY_D:
				_editor._duplicate_selected_bricks()
				_editor.get_viewport().set_input_as_handled()

## Handle Right Click interactions (Context Menus & Connection Deletion) & Manual Frame Selection
func graph_input(event: InputEvent):


	# Keyboard deletion of frames is handled in _unhandled_key_input, so it works even when
	# GraphEdit or another control has focus.

	# 1. Manual Hit-Test for Frames (Left Click Selection on Body)
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT and event.pressed:
		var graph_pos = _editor._graph_screen_to_content(event.position)

		# A click on a brick takes priority over the frame behind it.
		# If so, let Godot handle it (return immediately)
		if ConnectionInput.brick_at(_editor.graph_edit, graph_pos):
			return

		# Iterate over frames to find if we clicked one (ignoring bricks)
		var clicked_frame = ConnectionInput.frame_at(_editor.state_lanes.frames(), graph_pos)

		if clicked_frame:
			# Handle selection logic matching standard Godot behavior
			var append = Input.is_key_pressed(KEY_CTRL) or Input.is_key_pressed(KEY_SHIFT)
			if not append:
				_editor.selected_frames.clear()
				_editor.selected_bricks.clear()
				for child in _editor.graph_edit.get_children():
					if child is GraphNode or child is GraphFrame:
						child.selected = false

			clicked_frame.selected = true
			_editor._on_node_selected(clicked_frame) # Trigger update visuals

			# If click is in header area, set this as the active editing state
			var local_y = graph_pos.y - clicked_frame.position_offset.y
			if local_y < StateLanesView.FRAME_HEADER_HEIGHT:
				var state_idx = clicked_frame.get_meta("state_index", -1)
				if state_idx >= 0 and _editor.state_panel:
					_editor.state_panel.set_active_edit_state(state_idx)

			_editor.get_viewport().set_input_as_handled()
			return

	# 2. Right Click Logic
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
		var graph_pos = _editor._graph_screen_to_content(event.position)

		# A. Check Connections (High Priority - Deletion)
		# Use the tracked hovered connection for precise deletion
		if not _editor._hovered_connection.is_empty():
			# Capture state before deletion for undo/redo
			var state_before = _editor.history._serialize_graph_state()

			# Perform deletion
			_editor.graph_edit.disconnect_node(
				_editor._hovered_connection["from_node"],
				_editor._hovered_connection["from_port"],
				_editor._hovered_connection["to_node"],
				_editor._hovered_connection["to_port"]
			)
			_editor._explicit_connection_removals[_editor._connection_key(
				_editor._hovered_connection["from_node"], _editor._hovered_connection["from_port"],
				_editor._hovered_connection["to_node"], _editor._hovered_connection["to_port"]
			)] = true

			# Record undo/redo change
			if _editor.current_undo_manager:
				var state_after = _editor.history._serialize_graph_state()
				_editor.current_undo_manager.record_change(
					"Delete connection %s -> %s" % [_editor._hovered_connection["from_node"], _editor._hovered_connection["to_node"]],
					state_before,
					state_after
				)

			_editor._hovered_connection = {}  # Clear after deletion
			_editor.loader.save_bricks()
			return

		# B. Check for Bricks (Brick Context Menu)
		var clicked_brick = ConnectionInput.brick_at(_editor.graph_edit, graph_pos)

		if clicked_brick:
			# Ensure the brick is selected (so Apply Color etc. operate on it)
			if not clicked_brick.selected:
				# Clear other selections unless Ctrl/Shift held
				if not (Input.is_key_pressed(KEY_CTRL) or Input.is_key_pressed(KEY_SHIFT)):
					for child in _editor.graph_edit.get_children():
						if child is GraphNode or child is GraphFrame:
							child.selected = false
					_editor.selected_bricks.clear()
					_editor.selected_frames.clear()
				clicked_brick.selected = true
				_editor._on_node_selected(clicked_brick)
			_editor.context_menus.show_brick_menu(clicked_brick)
			return

		# C. Check for Frames (Frame Context Menu)
		var clicked_frame = ConnectionInput.frame_at(_editor.state_lanes.frames(), graph_pos)

		# If clicked a frame, show specific menu
		if clicked_frame:
			_editor.context_menus.show_frame_menu(clicked_frame)
			return


	# D. Background context menu (add bricks, paste): ContextMenus. The State items target the
	# ACTIVE EDIT STATE (right-click in the State Panel), the same layer new bricks go to.
		var has_selected = not (_editor.selected_bricks.is_empty() and _editor.selected_frames.is_empty())
		var state_idx = _editor.state_panel.get_active_edit_state() if _editor.state_panel else 0
		if state_idx < 0: state_idx = 0
		_editor.context_menus.show_background_menu(graph_pos, has_selected, not _editor.selected_bricks.is_empty(), state_idx)

## Handle direct input on frames to bypass GraphEdit selection clearing
func frame_input(event: InputEvent, frame: GraphFrame):
	if event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_LEFT:
			# Single Select Logic
			if not frame.selected:
				_editor.selected_frames.clear()
				_editor.selected_bricks.clear()
				for child in _editor.graph_edit.get_children():
					if child is GraphNode or child is GraphFrame:
						child.selected = false

				frame.selected = true
				_editor._on_node_selected(frame)
				_editor.state_lanes._update_graph_frames()

			# If click is in header area, set this as the active editing state
			if event.position.y < StateLanesView.FRAME_HEADER_HEIGHT:
				var state_idx = frame.get_meta("state_index", -1)
				if state_idx >= 0 and _editor.state_panel:
					_editor.state_panel.set_active_edit_state(state_idx)

		elif event.button_index == MOUSE_BUTTON_RIGHT:
			# Select frame if not selected (standard behavior)
			if not frame.selected:
				_editor.selected_frames.clear()
				_editor.selected_bricks.clear()
				for child in _editor.graph_edit.get_children():
					if child is GraphNode or child is GraphFrame:
						child.selected = false

				frame.selected = true
				_editor._on_node_selected(frame)
				_editor.state_lanes._update_graph_frames()

			# Trigger Context Menu (re-using main menu logic which creates it)
			# The frame consumes the click (mouse_filter STOP), so open the frame menu here.

			_editor.context_menus.show_frame_menu(frame)
			_editor.accept_event() # Consume right click

## Handle H, Alt+H, Ctrl+H for brick visibility (Blender-style)
func unhandled_key(event: InputEvent):
	if not _editor.visible or not _editor.is_inside_tree() or not _editor.graph_edit:
		return
	# Only handle shortcuts when GDLink panel has focus
	if not _editor._is_panel_focused():
		return

	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_H:
			if event.alt_pressed:
				_editor.edits.unhide_all_bricks()
				_editor.get_viewport().set_input_as_handled()
			elif event.ctrl_pressed:
				_editor.edits.hide_unselected_bricks()
				_editor.get_viewport().set_input_as_handled()
			elif not event.shift_pressed:  # Plain H only
				_editor.edits.hide_selected_bricks()
				_editor.get_viewport().set_input_as_handled()

		elif event.keycode == KEY_A and event.shift_pressed:
			# Shift+A: Add Menu (Blender Style) - shows category then brick type submenu (ContextMenus)
			_editor.context_menus.show_add_menu()
			_editor.get_viewport().set_input_as_handled()
