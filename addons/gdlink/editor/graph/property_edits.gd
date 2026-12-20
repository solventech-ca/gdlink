@tool
extends RefCounted

## Property save hooks and the pending undo step for a continuous editor change.
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
var _editor

# Pre-property-change state snapshot (captured BEFORE value changes, used as undo target)
var _pre_property_state: Dictionary = {}

# Property change debouncing for undo (groups continuous drag into one undo entry)
var _property_debounce_timer: Timer = null
var _debounce_state_before: Dictionary = {}  # First snapshot before a series of changes
var _debounce_brick_name: String = ""        # Brick name for undo description

func _init(editor) -> void:
	_editor = editor

func setup() -> void:
	# Create debounce timer for property change undo grouping
	# Groups continuous EditorSpinSlider drags into a single undo entry
	_property_debounce_timer = Timer.new()
	_property_debounce_timer.one_shot = true
	_property_debounce_timer.wait_time = 0.5
	_property_debounce_timer.timeout.connect(_on_property_debounce_timeout)
	_editor.add_child(_property_debounce_timer)

func has_pending_change() -> bool:
	return not _debounce_state_before.is_empty()

func discard_pending_change() -> void:
	_debounce_state_before = {}
	_debounce_brick_name = ""

func set_baseline(snapshot: Dictionary) -> void:
	_pre_property_state = snapshot

## Called when any property changes - auto-save and debounce undo recording
func property_changed(_brick: BrickNode):
	# Block re-entrant calls during undo/redo state restoration.
	# brick_factory.update_brick_controls() sets control values which can trigger signals
	# (e.g. ColorPickerButton.color_changed), causing spurious undo entries.
	if _editor._restoring_state:
		return

	# A Global copy's siblings take the same settings (one undo step covers them: it snapshots the whole graph).
	_editor.global_bricks.sync_siblings(_brick)

	# Refresh state dots if state_mask property changed
	if is_instance_valid(_brick) and _editor.state_panel:
		_editor.state_lanes._update_state_panel_dots()

	# Mark scene dirty so Godot auto-saves before running the game
	if _editor.editor_plugin:
		_editor.editor_plugin.get_editor_interface().mark_scene_as_unsaved()

	# On FIRST change in a series, capture the before-state from pre-property snapshot
	if _debounce_state_before.is_empty() and not _pre_property_state.is_empty():
		# Validate that pre_property_state has actual brick data (not just metadata keys)
		var has_bricks = false
		for key in _pre_property_state:
			if not key.begins_with("_"):
				has_bricks = true
				break
		if has_bricks:
			_debounce_state_before = _pre_property_state.duplicate(true)
			_debounce_brick_name = _brick.brick_name if is_instance_valid(_brick) else "brick"

	# Save immediately so changes persist
	_editor.loader.save_bricks()

	# Restart the debounce timer (groups rapid changes into one undo entry)
	if _property_debounce_timer:
		_property_debounce_timer.start()


## Called when a ColorPicker popup closes — return keyboard focus to _editor.graph_edit.
## ColorPicker is a separate Window; closing it leaves focus null/outside our panel,
## breaking the _is_panel_focused() check that guards CTRL-Z.
func _restore_focus_to_graph() -> void:
	if _editor.graph_edit and is_instance_valid(_editor.graph_edit):
		_editor.graph_edit.grab_focus()


## Called when property changes stop for 0.5s — record grouped undo entry
func _on_property_debounce_timeout():
	if _debounce_state_before.is_empty():
		return

	if not _editor.current_undo_manager:
		_debounce_state_before = {}
		return

	var state_after = _editor.history._serialize_graph_state()
	_editor.current_undo_manager.record_change("Edit %s property" % _debounce_brick_name,
			_debounce_state_before, state_after)

	# Update baseline for next change
	_pre_property_state = state_after
	_debounce_state_before = {}


## Force-record any pending debounced property change (call before undo/redo/node-switch)
func flush():
	if _property_debounce_timer and not _property_debounce_timer.is_stopped():
		_property_debounce_timer.stop()
		_on_property_debounce_timeout()

func _can_save() -> bool:
	return (is_instance_valid(_editor) and _editor.loading_brick_object != _editor.selected_object
			and not _editor._restoring_state)

## Connect all property control signals to trigger auto-save
func connect_signals(brick: BrickNode):
	var content = brick.get_node_or_null("ContentContainer")
	if not content:
		return

	# Connect Name field (nested in HeaderContainer -> HeaderContent)
	var header = brick.get_node_or_null("HeaderContainer")
	if header:
		var header_content = header.get_node_or_null("HeaderContent")
		if header_content:
			var name_edit = header_content.get_node_or_null("BrickNameEdit")
			if name_edit:
				name_edit.text_changed.connect(func(_text):
					if _can_save():
						_editor._node_dirty = true
						_editor.loader.save_bricks()
				, CONNECT_DEFERRED)

	# Connect Enable checkbox (nested in enable_container)
	var enable_checkbox = null
	for child in content.get_children():
		if child is HBoxContainer:
			enable_checkbox = child.get_node_or_null("EnableCheckbox")
			if enable_checkbox:
				enable_checkbox.toggled.connect(func(_value):
					if _can_save():
						_editor._node_dirty = true
						_editor.loader.save_bricks()
				, CONNECT_DEFERRED)
				break

	# Connect all property controls
	for child in content.get_children():
		if child.has_meta("property_name"):
			# Find the actual control (CheckBox, LineEdit, SpinBox, OptionButton)
			for control in child.get_children():
				if control is CheckBox:
					control.toggled.connect(func(_value):
						if _can_save():
							_editor._node_dirty = true
							_editor.loader.save_bricks()
					, CONNECT_DEFERRED)
				elif control is LineEdit:
					control.text_changed.connect(func(_text):
						if _can_save():
							_editor._node_dirty = true
							_editor.loader.save_bricks()
					, CONNECT_DEFERRED)
				elif control is SpinBox or control is EditorSpinSlider:
					control.value_changed.connect(func(_value):
						if _can_save():
							_editor._node_dirty = true
							_editor.loader.save_bricks()
					, CONNECT_DEFERRED)
				elif control is OptionButton:
					control.item_selected.connect(func(_index):
						if _can_save():
							_editor._node_dirty = true
							_on_option_changed(brick, child.get_meta("property_name"), control)
							_editor.loader.save_bricks()
					, CONNECT_DEFERRED)
				elif control is ColorPickerButton:
					control.color_changed.connect(func(_color):
						if _can_save():
							_editor._node_dirty = true
							_editor.loader.save_bricks()
					, CONNECT_DEFERRED)
					# Restore focus to _editor.graph_edit when the picker popup closes.
					# The popup is a separate Window that steals focus; without this,
					# focus is null after close and CTRL-Z fails _is_panel_focused().
					var popup = control.get_popup()
					if popup and not popup.popup_hide.is_connected(_restore_focus_to_graph):
						popup.popup_hide.connect(_restore_focus_to_graph)
				elif control.name == "Vector3Container":
					# Connect Vector3 SpinBox controls (nested inside Vector3Inputs container)
					var inputs_container = control.get_node_or_null("Vector3Inputs")
					if inputs_container:
						var spin_x = inputs_container.find_child("SpinX", true, false)
						var spin_y = inputs_container.find_child("SpinY", true, false)
						var spin_z = inputs_container.find_child("SpinZ", true, false)
						if spin_x:
							spin_x.value_changed.connect(func(_value):
								if _can_save():
									_editor._node_dirty = true
									_editor.loader.save_bricks()
							, CONNECT_DEFERRED)
						if spin_y:
							spin_y.value_changed.connect(func(_value):
								if _can_save():
									_editor._node_dirty = true
									_editor.loader.save_bricks()
							, CONNECT_DEFERRED)
						if spin_z:
							spin_z.value_changed.connect(func(_value):
								if _can_save():
									_editor._node_dirty = true
									_editor.loader.save_bricks()
							, CONNECT_DEFERRED)

## Handle special property changes like gate_type
func _on_option_changed(brick: BrickNode, prop_name: String, control: OptionButton):
	if not is_instance_valid(brick):
		return

	if prop_name == "gate_type":
		var new_type = control.get_item_text(control.selected)
		brick.brick_type = new_type

		# Rebuild the title from scratch (avoids doubled names such as "NADNAND")
		var brick_name_edit = brick.get_node_or_null("ContentContainer/HBoxContainer/BrickNameEdit")
		if brick_name_edit and brick_name_edit.text.strip_edges() != "":
			brick.title = new_type + " - " + brick_name_edit.text
		else:
			brick.title = new_type
