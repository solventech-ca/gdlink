@tool
extends Panel

const VariableText = preload("res://addons/gdlink/editor/variables/variable_text.gd")

const VariableInputs = preload("res://addons/gdlink/editor/variables/variable_inputs.gd")
var _inputs = VariableInputs.new()

## LocalVariablesPanel - Floating panel on canvas for per-node variables

signal variable_changed(var_name: String, value: Variant)
signal variable_deleted(var_name: String)
signal variable_renamed(old_name: String, new_name: String, value: Variant)

const LocalVariablesManagerClass = preload("res://addons/gdlink/editor/variables/local_variables_manager.gd")
const LimitSpinFactory = preload("res://addons/gdlink/editor/variables/limit_spin_factory.gd")
const VariableTypes = preload("res://addons/gdlink/editor/variables/variable_types.gd")
var _local_manager := LocalVariablesManagerClass.new()
const TIMER_TYPE := "Timer"
const TRANSFORM2D_TYPE := "Transform2D"
const TRANSFORM3D_TYPE := "Transform3D"
const NARRATION_TYPE := "Narration"
const NARRATION_GROUP_TYPE := "Narration Group"
const PANEL_DEFAULT_SIZE := Vector2(250, 400)
const PANEL_MIN_WIDTH := 210.0
const PANEL_MIN_EXPANDED_HEIGHT := 140.0
const PANEL_EDGE_MARGIN := 16.0

var current_node: Node = null
var is_collapsed: bool = true
var editor_scale: float = 1.0  # DPI scaling factor

# UI refs
var title_label: Label
var collapse_btn: Button
var content: VBoxContainer
var node_label: Label
var vars_list: VBoxContainer
var add_btn: Button

# Position locking - only lock horizontal position, allow vertical resize
var locked_position: bool = true
var target_offset_left: float = 0.0
var target_offset_right: float = 0.0
var target_offset_top: float = 0.0
# Don't lock offset_bottom - allow collapse/expand to change height

## Set DPI scale factor for UI sizing
func set_editor_scale(scale: float):
	editor_scale = scale

## Lock horizontal position (left/right/top) - called after initial setup
func lock_position():
	target_offset_left = offset_left
	target_offset_right = offset_right
	target_offset_top = offset_top
	locked_position = true

func _ready():
	setup_ui()
	_set_collapsed(true)
	# Ensure clicks work and block graph input behind panel
	mouse_filter = Control.MOUSE_FILTER_STOP

## Lock panel to top-right horizontal position - prevent drift (but allow vertical resize)
func _process(_delta):
	if locked_position:
		# Only lock left/right/top - allow bottom to change for collapse/expand
		if offset_left != target_offset_left or offset_right != target_offset_right or offset_top != target_offset_top:
			# Force horizontal position back
			offset_left = target_offset_left
			offset_right = target_offset_right
			offset_top = target_offset_top

		# Also lock anchors to top-right
		if anchor_left != 1.0 or anchor_right != 1.0 or anchor_top != 0.0 or anchor_bottom != 0.0:
			set_anchors_preset(Control.PRESET_TOP_RIGHT, false)
			grow_horizontal = Control.GROW_DIRECTION_BEGIN
	if not is_collapsed:
		var clamped_height := _clamp_expanded_height(expanded_height)
		if not is_equal_approx(clamped_height, expanded_height):
			expanded_height = clamped_height
			_apply_layout()
	var clamped_width := _clamp_panel_width(custom_minimum_size.x)
	if not is_equal_approx(clamped_width, custom_minimum_size.x):
		custom_minimum_size.x = clamped_width
		size.x = clamped_width

func setup_ui():
	# Content Container (with DPI-scaled margins)
	var margin_container = MarginContainer.new()
	margin_container.set_anchors_preset(Control.PRESET_FULL_RECT)
	margin_container.add_theme_constant_override("margin_left", int(5 / editor_scale))
	margin_container.add_theme_constant_override("margin_right", int(5 / editor_scale))
	margin_container.add_theme_constant_override("margin_top", int(5 / editor_scale))
	margin_container.add_theme_constant_override("margin_bottom", int(5 / editor_scale))
	margin_container.mouse_filter = Control.MOUSE_FILTER_IGNORE # Let click pass to panel
	add_child(margin_container)

	# Main VBox
	var vbox = VBoxContainer.new()
	vbox.size_flags_vertical = Control.SIZE_EXPAND_FILL
	margin_container.add_child(vbox)

	# Header (fixed position - not draggable)
	var header = HBoxContainer.new()
	vbox.add_child(header)

	title_label = Label.new()
	title_label.text = "LOCAL VARIABLES"
	title_label.add_theme_font_size_override("font_size", int(12 / editor_scale))
	title_label.add_theme_color_override("font_color", Color(0.3, 0.6, 0.9))
	title_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	header.add_child(title_label)

	collapse_btn = Button.new()
	collapse_btn.text = "+"
	collapse_btn.toggle_mode = false
	collapse_btn.custom_minimum_size = Vector2(24 / editor_scale, 24 / editor_scale)
	collapse_btn.tooltip_text = "Expand/Collapse"
	collapse_btn.pressed.connect(_on_collapse_toggled)
	header.add_child(collapse_btn)

	# Content (collapsible)
	content = VBoxContainer.new()
	content.size_flags_vertical = Control.SIZE_EXPAND_FILL # Expand to fill panel height
	content.visible = false  # Start collapsed
	vbox.add_child(content)

	node_label = Label.new()
	node_label.text = "No node selected"
	node_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	content.add_child(node_label)

	var scroll = ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(0, 60 / editor_scale)
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	content.add_child(scroll)

	vars_list = VBoxContainer.new()
	vars_list.size_flags_horizontal = Control.SIZE_EXPAND_FILL # Ensure list fills width
	scroll.add_child(vars_list)

	add_btn = Button.new()
	add_btn.text = "+ Add Local Variable"
	add_btn.pressed.connect(_on_add_variable)
	content.add_child(add_btn)

	# Apply style
	var style = StyleBoxFlat.new()
	style.bg_color = Color(0.15, 0.15, 0.2, 0.95)
	style.border_color = Color(0.3, 0.6, 0.9)
	style.set_border_width_all(2)
	style.set_corner_radius_all(4)
	add_theme_stylebox_override("panel", style)

	# Resize Handle (Bottom Left for Right-side panel)
	var resize_handle = Button.new()
	resize_handle.name = "ResizeHandle"
	resize_handle.mouse_filter = Control.MOUSE_FILTER_PASS
	resize_handle.custom_minimum_size = Vector2(16 / editor_scale, 16 / editor_scale)
	resize_handle.flat = true
	resize_handle.text = "/" # Diagonal resize marker
	resize_handle.add_theme_font_size_override("font_size", 10)
	resize_handle.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))

	# Position in bottom LEFT corner using anchors
	add_child(resize_handle)
	resize_handle.set_anchors_preset(Control.PRESET_BOTTOM_LEFT)
	resize_handle.offset_left = 0
	resize_handle.offset_bottom = 0
	resize_handle.offset_top = -20
	resize_handle.offset_right = 20

	resize_handle.gui_input.connect(_on_resize_handle_gui_input)

	# Ensure we grow to the left
	grow_horizontal = Control.GROW_DIRECTION_BEGIN

	# Load saved size
	var saved_size_value = ProjectSettings.get_setting("gdlink/local_vars_panel_size", PANEL_DEFAULT_SIZE)
	var saved_size: Vector2 = saved_size_value if saved_size_value is Vector2 else PANEL_DEFAULT_SIZE
	expanded_height = _clamp_expanded_height(saved_size.y)
	# The saved width is ignored on purpose: a stale width could put the panel off screen.
	# Always reset to sensible default width on load.
	custom_minimum_size.x = PANEL_DEFAULT_SIZE.x

	# Initial Layout
	_apply_layout()

	# Force collapsed state to prevent huge initial height
	if is_collapsed:
		custom_minimum_size.y = 40
		size.y = 40
		expanded_height = _clamp_expanded_height(saved_size.y) # Preserve expanded height logic

var resizing = false
var resize_start_pos = Vector2()
var resize_start_size = Vector2()
var expanded_height = 400.0

func _on_resize_handle_gui_input(event):
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_LEFT:
			if event.pressed:
				resizing = true
				resize_start_pos = get_global_mouse_position()
				resize_start_size = custom_minimum_size
			else:
				resizing = false
				# Save new size
				if not is_collapsed:
					expanded_height = custom_minimum_size.y
					_save_expanded_height()

	elif event is InputEventMouseMotion and resizing:
		var diff = get_global_mouse_position() - resize_start_pos

		# Invert X axis: Dragging LEFT (negative diff) INCREASE width
		var new_width = resize_start_size.x - diff.x
		var new_height = resize_start_size.y + diff.y # Dragging DOWN still increases height

		# Get dynamic minimum size from content to prevent crushing UI
		var safe_min_y = 100.0
		if get_child_count() > 0:
			var margin_container = get_child(0)
			if margin_container is MarginContainer:
				safe_min_y = margin_container.get_combined_minimum_size().y

		var new_size = Vector2(new_width, new_height)
		new_size.x = _clamp_panel_width(max(PANEL_MIN_WIDTH, new_size.x)) # Ensure enough space for Label+Spinbox+Button

		if is_collapsed:
			# Lock height if collapsed
			new_size.y = 40
		else:
			new_size.y = _clamp_expanded_height(max(safe_min_y, new_size.y))

		custom_minimum_size = new_size
		if not is_collapsed:
			expanded_height = new_size.y

func _save_expanded_height():
	if not is_collapsed:
		expanded_height = _clamp_expanded_height(custom_minimum_size.y)
		custom_minimum_size.y = expanded_height
		ProjectSettings.set_setting("gdlink/local_vars_panel_size", custom_minimum_size)
		ProjectSettings.save()

func _on_collapse_toggled():
	_set_collapsed(not is_collapsed)

func _set_collapsed(collapsed: bool):
	is_collapsed = collapsed
	content.visible = not collapsed
	collapse_btn.text = "+" if collapsed else "-"
	_apply_layout()
	if not collapsed:
		refresh()

func _apply_layout():
	var header_height := 40.0
	if is_collapsed:
		custom_minimum_size.y = header_height
		# Keep X width
	else:
		expanded_height = _clamp_expanded_height(expanded_height)
		custom_minimum_size.y = expanded_height
	custom_minimum_size.x = _clamp_panel_width(custom_minimum_size.x)

	# Force update
	size = custom_minimum_size

func _clamp_expanded_height(value: float) -> float:
	var scale_floor: float = max(editor_scale, 0.01)
	var min_height: float = PANEL_MIN_EXPANDED_HEIGHT / scale_floor
	var max_height: float = _get_available_panel_height()
	if max_height < min_height:
		min_height = max_height
	return clamp(value, min_height, max_height)

func _get_available_panel_height() -> float:
	var available_height: float = get_viewport_rect().size.y
	var parent_control := get_parent() as Control
	if parent_control:
		available_height = parent_control.size.y
	var top_offset := target_offset_top if locked_position else offset_top
	var scale_floor: float = max(editor_scale, 0.01)
	var edge_margin: float = PANEL_EDGE_MARGIN / scale_floor
	return max(80.0, available_height - top_offset - edge_margin)

func _clamp_panel_width(value: float) -> float:
	var available_width: float = get_viewport_rect().size.x
	var parent_control := get_parent() as Control
	if parent_control:
		available_width = parent_control.size.x
	var scale_floor: float = max(editor_scale, 0.01)
	var edge_margin: float = PANEL_EDGE_MARGIN / scale_floor
	var max_width: float = max(PANEL_MIN_WIDTH, available_width - edge_margin)
	return clamp(value, PANEL_MIN_WIDTH, max_width)

func refresh_layout():
	_apply_layout()

func set_current_node(node: Node):
	current_node = node
	refresh()

func refresh():
	# Clear existing
	for child in vars_list.get_children():
		child.queue_free()

	if not current_node or not is_instance_valid(current_node):
		node_label.text = "No node selected"
		return

	node_label.text = "Node: " + current_node.name

	# Get local variables
	if not current_node.has_meta("local_variables"):
		var empty = Label.new()
		empty.text = "(No local variables)"
		empty.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))
		vars_list.add_child(empty)
		return

	var local_vars: Dictionary = current_node.get_meta("local_variables")
	var var_names := local_vars.keys()
	for i in range(var_names.size()):
		var var_name = var_names[i]
		var value = local_vars[var_name]
		_create_variable_row(var_name, value, i, var_names.size())

func _infer_local_var_type(var_name: String, value: Variant) -> String:
	var declared_type := _local_manager.get_variable_type(current_node, var_name)
	return declared_type if declared_type != "" else VariableTypes.infer(value)

func _timer_preview(value: Variant) -> String:
	var timer_value: Dictionary = LocalVariablesManagerClass.normalize_timer_value(value)
	var mode := str(timer_value.get("mode", "Count Up"))
	var format := str(timer_value.get("format", "MM:SS"))
	var elapsed := snapped(float(timer_value.get("elapsed_seconds", 0.0)), 0.001)
	var duration := snapped(float(timer_value.get("duration_seconds", 0.0)), 0.001)
	var state := "running" if bool(timer_value.get("running", false)) else ("paused" if bool(timer_value.get("paused",
			false)) else "idle")
	if mode == "Count Down":
		var remaining := snapped(max(duration - elapsed, 0.0), 0.001)
		return "%s | %s | remaining=%s / duration=%s | %s" % [mode, format, remaining, duration, state]
	return "%s | %s | elapsed=%s | %s" % [mode, format, elapsed, state]

func _format_variable_tooltip(scope: String, var_name: String, var_type: String, value: Variant) -> String:
	var display_type := var_type if not var_type.is_empty() else type_string(typeof(value))
	var lines := PackedStringArray([
		"%s variable: %s" % [scope, var_name],
		"Type: %s" % display_type,
		"Value: %s" % VariableText.preview(value)
	])
	return "\n".join(lines)

func _is_local_variable_debug_enabled(var_name: String) -> bool:
	if not current_node or not is_instance_valid(current_node):
		return false
	var debug_map: Dictionary = current_node.get_meta("local_var_debug", {})
	return bool(debug_map.get(var_name, false))

func _set_local_variable_debug(var_name: String, enabled: bool) -> void:
	if not current_node or not is_instance_valid(current_node):
		return
	var debug_map: Dictionary = current_node.get_meta("local_var_debug", {})
	if enabled:
		debug_map[var_name] = true
	else:
		debug_map.erase(var_name)
	current_node.set_meta("local_var_debug", debug_map)

func _format_variable_edit_text(value: Variant, type_idx: int) -> String:
	var type_name: String = {7: "Array", 12: TRANSFORM2D_TYPE, 13: TRANSFORM3D_TYPE}.get(type_idx, "")
	return VariableText.edit_text(value, type_name)

func _parse_array_literal(text: String) -> Array:
	return VariableText.parse_array_literal(text)

func _create_variable_row(var_name: String, value: Variant, index: int, total_count: int):
	var row = HBoxContainer.new()
	var value_type := _infer_local_var_type(var_name, value)
	var variable_tooltip := _format_variable_tooltip("Local", var_name, value_type, value)
	row.tooltip_text = variable_tooltip

	var name_label = Label.new()
	name_label.text = var_name + ":"
	name_label.custom_minimum_size = Vector2(60, 0) # Reduced min width
	name_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL # Share space
	name_label.clip_text = true # Prevent overflow
	name_label.tooltip_text = variable_tooltip
	row.add_child(name_label)

	var value_edit: Control
	if value is bool:
		var checkbox = CheckBox.new()
		checkbox.button_pressed = value
		checkbox.toggled.connect(func(new_val): _on_value_changed(var_name, new_val))
		value_edit = checkbox
	elif value is Color:
		var color_btn = ColorPickerButton.new()
		color_btn.custom_minimum_size = Vector2(60, 24)
		color_btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		color_btn.color = value
		color_btn.edit_alpha = true
		color_btn.color_changed.connect(func(new_color): _on_value_changed(var_name, new_color))
		value_edit = color_btn
	elif value is int or value is float:
		var spinbox = LimitSpinFactory.create_compact()
		spinbox.custom_minimum_size = Vector2(60, 0)
		spinbox.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		spinbox.min_value = -999999
		spinbox.max_value = 999999
		spinbox.step = 1 if value is int else 0.1
		spinbox.value = value
		spinbox.value_changed.connect(func(new_val): _on_value_changed(var_name, new_val))
		value_edit = spinbox
	elif value_type == TIMER_TYPE:
		var label = Label.new()
		label.text = _timer_preview(value)
		label.clip_text = true
		value_edit = label
	elif value_type == TRANSFORM2D_TYPE or value_type == TRANSFORM3D_TYPE:
		var label = Label.new()
		label.text = VariableText.preview(value)
		label.clip_text = true
		value_edit = label
	elif value is Array:
		var array_edit = TextEdit.new()
		array_edit.name = "ArrayTextEdit"
		array_edit.custom_minimum_size = Vector2(0, 72)
		array_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		array_edit.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
		array_edit.text = VariableText.preview(value)
		array_edit.focus_exited.connect(func(): _on_value_changed(var_name, _parse_array_literal(array_edit.text)))
		value_edit = array_edit
	else:
		# String / Vector / Others
		var line_edit = LineEdit.new()
		line_edit.custom_minimum_size = Vector2(60, 0)
		line_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		line_edit.text = str(value)
		line_edit.text_changed.connect(func(new_text): _on_value_changed(var_name, new_text))
		value_edit = line_edit

	value_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	value_edit.tooltip_text = variable_tooltip
	row.add_child(value_edit)

	var move_up_btn = Button.new()
	move_up_btn.text = "^"
	move_up_btn.custom_minimum_size = Vector2(24, 0)
	move_up_btn.tooltip_text = "Move variable up"
	move_up_btn.disabled = index <= 0
	move_up_btn.pressed.connect(func(): _move_variable(var_name, -1))
	row.add_child(move_up_btn)

	var move_down_btn = Button.new()
	move_down_btn.text = "v"
	move_down_btn.custom_minimum_size = Vector2(24, 0)
	move_down_btn.tooltip_text = "Move variable down"
	move_down_btn.disabled = index >= total_count - 1
	move_down_btn.pressed.connect(func(): _move_variable(var_name, 1))
	row.add_child(move_down_btn)

	# Edit Button (Gear/Pencil)
	var edit_btn = Button.new()
	edit_btn.text = "Edit"
	edit_btn.custom_minimum_size = Vector2(24, 0)
	edit_btn.tooltip_text = "Edit Variable (Type/Name/Value)"
	edit_btn.pressed.connect(func(): _show_variable_dialog(true, var_name, value))
	row.add_child(edit_btn)

	# Constraints Button (only meaningful for numeric values)
	var constraints_btn = Button.new()
	var constraints := _get_local_constraints(var_name)
	constraints_btn.text = "Limits" + ("*" if not constraints.is_empty() else "")
	constraints_btn.tooltip_text = "Configure min/max limits for this variable"
	constraints_btn.disabled = not (value is int or value is float)
	if not constraints_btn.disabled:
		constraints_btn.pressed.connect(func(): _show_constraints_dialog(var_name))
	row.add_child(constraints_btn)

	var debug_btn = Button.new()
	debug_btn.text = "Debug"
	debug_btn.toggle_mode = true
	debug_btn.button_pressed = _is_local_variable_debug_enabled(var_name)
	debug_btn.custom_minimum_size = Vector2(44, 0)
	debug_btn.tooltip_text = "Watch this local variable in the Visual Debug Console"
	var debug_icon = get_theme_icon("Debug", "EditorIcons")
	if debug_icon:
		debug_btn.icon = debug_icon
		debug_btn.text = ""
		debug_btn.custom_minimum_size = Vector2(28, 0)
	debug_btn.toggled.connect(func(pressed: bool): _set_local_variable_debug(var_name, pressed))
	row.add_child(debug_btn)

	# Delete Button
	var delete_btn = Button.new()
	delete_btn.text = "x"
	delete_btn.custom_minimum_size = Vector2(24, 0)
	delete_btn.tooltip_text = "Delete Variable"
	delete_btn.pressed.connect(func(): _on_delete_variable(var_name))
	row.add_child(delete_btn)

	vars_list.add_child(row)

func _move_variable(var_name: String, delta: int):
	if not current_node or not is_instance_valid(current_node):
		return
	if not current_node.has_meta("local_variables"):
		return
	var local_vars: Dictionary = current_node.get_meta("local_variables")
	if not local_vars.has(var_name):
		return
	var keys: Array = local_vars.keys()
	var current_index: int = keys.find(var_name)
	if current_index == -1:
		return
	var new_index: int = clamp(current_index + delta, 0, keys.size() - 1)
	if new_index == current_index:
		return
	keys.remove_at(current_index)
	keys.insert(new_index, var_name)
	var reordered := {}
	for key in keys:
		reordered[key] = local_vars[key]
	current_node.set_meta("local_variables", reordered)
	variable_changed.emit(var_name, reordered[var_name])
	refresh()

func _on_value_changed(var_name: String, value: Variant):
	if not current_node or not is_instance_valid(current_node):
		return

	_local_manager.set_variable(current_node, var_name, value)
	variable_changed.emit(var_name, current_node.get_meta("local_variables").get(var_name, value))

func _on_delete_variable(var_name: String):
	if not current_node or not is_instance_valid(current_node):
		return

	_local_manager.delete_variable(current_node, var_name)
	variable_deleted.emit(var_name)
	refresh()

func _on_add_variable():
	_show_variable_dialog(false)

func _show_variable_dialog(is_edit_mode: bool, var_name_to_edit: String = "", current_val: Variant = null):
	if not current_node or not is_instance_valid(current_node):
		push_warning("No node selected")
		return

	var dialog = AcceptDialog.new()
	dialog.title = "Edit Variable" if is_edit_mode else "Add Local Variable"

	var vbox = VBoxContainer.new()
	dialog.add_child(vbox)

	var name_label = Label.new()
	name_label.text = "Variable Name:"
	vbox.add_child(name_label)

	var name_edit = LineEdit.new()
	name_edit.placeholder_text = "variable_name"
	if is_edit_mode:
		name_edit.text = var_name_to_edit
		# A rename deletes the old variable.
	vbox.add_child(name_edit)

	var validation_label = Label.new()
	validation_label.text = ""
	validation_label.visible = false
	validation_label.add_theme_color_override("font_color", Color(1.0, 0.35, 0.25))
	vbox.add_child(validation_label)

	var type_label = Label.new()
	type_label.text = "Type:"
	vbox.add_child(type_label)

	var type_option = OptionButton.new()
	type_option.add_item("Integer", 0)
	type_option.add_item("Float", 1)
	type_option.add_item("Boolean", 2)
	type_option.add_item("String", 3)
	type_option.add_item("Vector2", 4)
	type_option.add_item("Vector3", 5)
	type_option.add_item("Vector4", 6)
	type_option.add_item("Array", 7)
	type_option.add_item("Color", 8)
	type_option.add_item(TIMER_TYPE, 9)
	type_option.add_item(NARRATION_TYPE, 10)
	type_option.add_item(NARRATION_GROUP_TYPE, 11)
	type_option.add_item(TRANSFORM2D_TYPE, 12)
	type_option.add_item(TRANSFORM3D_TYPE, 13)

	var initial_type_idx = 0
	if is_edit_mode:
		match _infer_local_var_type(var_name_to_edit, current_val):
			"Integer": initial_type_idx = 0
			"Float": initial_type_idx = 1
			"Boolean": initial_type_idx = 2
			"String": initial_type_idx = 3
			"Vector2": initial_type_idx = 4
			"Vector3": initial_type_idx = 5
			"Vector4": initial_type_idx = 6
			"Array": initial_type_idx = 7
			"Color": initial_type_idx = 8
			TIMER_TYPE: initial_type_idx = 9
			"Speech", NARRATION_TYPE: initial_type_idx = 10
			NARRATION_GROUP_TYPE: initial_type_idx = 11
			TRANSFORM2D_TYPE: initial_type_idx = 12
			TRANSFORM3D_TYPE: initial_type_idx = 13

	type_option.select(initial_type_idx)
	vbox.add_child(type_option)

	var value_label = Label.new()
	value_label.text = "Value:"
	vbox.add_child(value_label)

	var value_container = VBoxContainer.new()
	vbox.add_child(value_container)

	# Update input based on type
	_update_add_var_dialog_input(initial_type_idx, value_container)

	# Pre-fill value if editing
	if is_edit_mode:
		_prefill_dialog_value(value_container.get_child(0), current_val, initial_type_idx)

	type_option.item_selected.connect(func(index: int):
		_update_add_var_dialog_input(index, value_container)
	)

	var validate_name = func() -> bool:
		var candidate: String = name_edit.text.strip_edges()
		var message := ""
		if candidate.is_empty():
			message = "Variable name is required."
		elif (not is_edit_mode or candidate != var_name_to_edit) and _local_manager.has_variable(current_node, candidate):
			message = "Variable name already exists."
		validation_label.text = message
		validation_label.visible = not message.is_empty()
		var ok_button := dialog.get_ok_button()
		if ok_button:
			ok_button.disabled = not message.is_empty()
		return message.is_empty()

	name_edit.text_changed.connect(func(_new_text: String):
		validate_name.call()
	)

	dialog.confirmed.connect(func():
		var new_var_name = name_edit.text.strip_edges()
		if not validate_name.call():
			name_edit.grab_focus()
			return

		var selected_type = type_option.get_selected_id()
		var input_control = value_container.get_child(0) if value_container.get_child_count() > 0 else null
		var new_value: Variant = _get_value_from_input(input_control, selected_type)
		var new_type: String = type_option.get_item_text(type_option.selected)

		if is_edit_mode and new_var_name != var_name_to_edit:
			if _local_manager.rename_variable(current_node, var_name_to_edit, new_var_name):
				_local_manager.set_variable_type(current_node, new_var_name, new_type)
				_local_manager.set_variable(current_node, new_var_name, new_value)
				refresh()
				variable_renamed.emit(var_name_to_edit, new_var_name, current_node.get_meta("local_variables").get(new_var_name,
						new_value))
				dialog.queue_free()
				return

		_save_variable(new_var_name, new_value, new_type)
		dialog.queue_free()
	)

	dialog.canceled.connect(func(): dialog.queue_free())
	get_tree().root.add_child(dialog)
	dialog.popup_centered()
	validate_name.call()

func _save_variable(var_name, value, var_type: String = ""):
	if var_type != "":
		_local_manager.set_variable_type(current_node, var_name, var_type)
	_local_manager.set_variable(current_node, var_name, value)
	refresh()
	variable_changed.emit(var_name, current_node.get_meta("local_variables").get(var_name, value))

func _update_add_var_dialog_input(selected_type: int, container: VBoxContainer):
	if container.get_child_count() > 0:
		container.get_child(0).queue_free()

	var control: Control
	match selected_type:
		2: # Boolean
			var check_box = CheckBox.new()
			check_box.text = "True"
			control = check_box
		3: # String
			var line_edit = LineEdit.new()
			line_edit.placeholder_text = "Enter text"
			control = line_edit
		10: # Narration (multi-line BBCode + {Token} interpolation)
			control = _inputs.build_narration_input()
		11: # Narration Group (Array of Narration strings — dialog manager)
			control = _inputs.build_narration_group_input()
		7: # Array
			var text_edit = TextEdit.new()
			text_edit.custom_minimum_size = Vector2(0, 80)
			text_edit.text = "[]"
			text_edit.placeholder_text = "[1, 2, 3] or [\"a\", \"b\"]"
			control = text_edit
		8: # Color (RGBA)
			var color_picker_btn = ColorPickerButton.new()
			color_picker_btn.custom_minimum_size = Vector2(60, 28)
			color_picker_btn.color = Color.WHITE
			color_picker_btn.edit_alpha = true
			control = color_picker_btn
		9: # Timer
			control = _inputs.build_timer_input()
		12: # Transform2D
			var line_edit = LineEdit.new()
			line_edit.placeholder_text = "Identity: position (0, 0), rotation 0 deg, scale (1, 1)"
			line_edit.tooltip_text = "Leave blank for Identity. Advanced: Transform2D(xx, xy, yx, yy, ox, oy)."
			control = line_edit
		13: # Transform3D
			var line_edit = LineEdit.new()
			line_edit.placeholder_text = "Identity: origin (0, 0, 0), rotation 0 deg, scale (1, 1, 1)"
			line_edit.tooltip_text = "Leave blank for Identity. Advanced: Transform3D(12 floats: basis then origin)."
			control = line_edit
		4, 5, 6: # Vectors
			var line_edit = LineEdit.new()
			match selected_type:
				4: line_edit.placeholder_text = "(0, 0)"
				5: line_edit.placeholder_text = "(0, 0, 0)"
				6: line_edit.placeholder_text = "(0, 0, 0, 0)"
			control = line_edit
		_: # Int/Float
			var spinbox = LimitSpinFactory.create_compact()
			spinbox.min_value = -999999
			spinbox.max_value = 999999
			spinbox.step = 1 if selected_type == 0 else 0.1
			spinbox.allow_greater = true
			spinbox.allow_lesser = true
			control = spinbox

	container.add_child(control)

func _prefill_dialog_value(control: Control, value: Variant, type_idx: int):
	if not control: return

	if type_idx == 2 and control is CheckBox:
		control.button_pressed = bool(value)
	elif (type_idx == 0 or type_idx == 1) and (control is SpinBox or control is EditorSpinSlider):
		control.value = float(value)
	elif type_idx == 7 and control is TextEdit:
		control.text = _format_variable_edit_text(value, type_idx)
	elif type_idx == 10 and control is VBoxContainer:
		var nar_text_edit: TextEdit = control.get_node_or_null("NarrationEdit")
		if nar_text_edit:
			nar_text_edit.text = str(value)
			_inputs.refresh_narration_preview(control)
	elif type_idx == 11 and control is VBoxContainer:
		var lines: Array = []
		if value is Array:
			for v in value:
				lines.append(str(v))
		elif value is String:
			lines = (value as String).split("\n", false)
		_inputs.load_narration_group_lines(control, lines)
	elif type_idx == 8 and control is ColorPickerButton:
		control.color = value if value is Color else Color.WHITE
	elif type_idx == 9 and control is VBoxContainer:
		var normalized: Dictionary = LocalVariablesManagerClass.normalize_timer_value(value)
		var mode_option: OptionButton = control.get_node("ModeRow/TimerMode")
		var format_option: OptionButton = control.get_node("FormatRow/TimerFormat")
		var duration_row: HBoxContainer = control.get_node("DurationRow")
		var duration_spin: Range = control.get_node("DurationRow/TimerDuration")
		var elapsed_spin: Range = control.get_node("TimerElapsedRow/TimerElapsed")
		var running_check: CheckBox = control.get_node("TimerStateRow/TimerRunning")
		var paused_check: CheckBox = control.get_node("TimerStateRow/TimerPaused")
		var is_count_down: bool = str(normalized.get("mode", "Count Up")) == "Count Down"
		mode_option.select(1 if is_count_down else 0)
		var selected_format := str(normalized.get("format", "MM:SS"))
		for i in range(format_option.item_count):
			if format_option.get_item_text(i) == selected_format:
				format_option.select(i)
				break
		duration_row.visible = is_count_down
		duration_spin.value = float(normalized.get("duration_seconds", 10.0))
		elapsed_spin.value = float(normalized.get("elapsed_seconds", 0.0))
		running_check.button_pressed = bool(normalized.get("running", false))
		paused_check.button_pressed = bool(normalized.get("paused", false))
	elif (type_idx == 12 or type_idx == 13) and control is LineEdit:
		control.text = _format_variable_edit_text(value, type_idx)
	elif control is LineEdit:
		control.text = str(value)

func _get_value_from_input(control: Control, type_idx: int) -> Variant:
	if not control: return null

	match type_idx:
		0: return int((control as Range).value)
		1: return float((control as Range).value)
		2: return (control as CheckBox).button_pressed
		3: return (control as LineEdit).text
		10:
			if control is VBoxContainer:
				var nar_edit: TextEdit = control.get_node_or_null("NarrationEdit")
				return nar_edit.text if nar_edit else ""
			return ""
		11:
			if control is VBoxContainer:
				return _inputs.collect_narration_group_lines(control)
			return []
		7: # Array
			var text = (control as TextEdit).text
			return _parse_array_literal(text)
		8: # Color
			return (control as ColorPickerButton).color
		9: # Timer
			if control is VBoxContainer:
				var mode_option: OptionButton = control.get_node("ModeRow/TimerMode")
				var format_option: OptionButton = control.get_node("FormatRow/TimerFormat")
				var duration_spin: Range = control.get_node("DurationRow/TimerDuration")
				var elapsed_spin: Range = control.get_node("TimerElapsedRow/TimerElapsed")
				var running_check: CheckBox = control.get_node("TimerStateRow/TimerRunning")
				var paused_check: CheckBox = control.get_node("TimerStateRow/TimerPaused")
				var timer_value: Dictionary = LocalVariablesManagerClass.make_timer_value(
					mode_option.get_item_text(mode_option.selected),
					float(duration_spin.value),
					format_option.get_item_text(format_option.selected)
				)
				timer_value["elapsed_seconds"] = max(float(elapsed_spin.value), 0.0)
				timer_value["running"] = running_check.button_pressed
				timer_value["paused"] = paused_check.button_pressed
				return timer_value
			return LocalVariablesManagerClass.make_timer_value()
		12: # Transform2D
			if control is LineEdit:
				var text := (control as LineEdit).text.strip_edges()
				if text.is_empty():
					return Transform2D.IDENTITY
				var parsed = GDLinkEditorGraph.parse_value(text)
				if parsed is Transform2D:
					return parsed
				push_warning(("Transform2D value '%s' could not be parsed; using IDENTITY. Expected: Transform2D(xx, xy, yx, yy, "
						+ "ox, oy)") % text)
			return Transform2D.IDENTITY
		13: # Transform3D
			if control is LineEdit:
				var text := (control as LineEdit).text.strip_edges()
				if text.is_empty():
					return Transform3D.IDENTITY
				var parsed = GDLinkEditorGraph.parse_value(text)
				if parsed is Transform3D:
					return parsed
				push_warning(("Transform3D value '%s' could not be parsed; using IDENTITY. Expected: "
						+ "Transform3D(basis_xx..basis_zz, origin_x, origin_y, origin_z) — 12 floats.") % text)
			return Transform3D.IDENTITY
		4, 5, 6: # Vectors
			var text = (control as LineEdit).text
			var result = (GDLinkEditorGraph.parse_value("Vector" + str(type_idx-2) + text)
					if not text.begins_with("Vector") else GDLinkEditorGraph.parse_value(text))
			# Fallback for short input such as "(1, 2)"
			if result == null: result = GDLinkEditorGraph.parse_value(text)
			return result if result else (Vector2.ZERO if type_idx==4 else Vector3.ZERO)
		_: return 0

func _get_local_constraints(var_name: String) -> Dictionary:
	if not current_node or not current_node.has_meta("local_var_constraints"):
		return {}
	var constraints: Dictionary = current_node.get_meta("local_var_constraints")
	var entry = constraints.get(var_name, {})
	return entry if entry is Dictionary else {}

func _show_constraints_dialog(var_name: String):
	if not current_node or not is_instance_valid(current_node):
		return

	var dialog = AcceptDialog.new()
	dialog.title = "Variable Limits (%s)" % var_name

	var existing := _get_local_constraints(var_name)
	var container = VBoxContainer.new()
	container.custom_minimum_size = Vector2(220, 0)
	container.theme = get_theme()
	container.add_theme_constant_override("separation", 8)
	dialog.add_child(container)

	var enable_check = CheckBox.new()
	enable_check.text = "Enable min/max limits"
	enable_check.button_pressed = not existing.is_empty()
	container.add_child(enable_check)

	var limits_grid = GridContainer.new()
	limits_grid.columns = 2
	limits_grid.add_theme_constant_override("h_separation", 8)
	limits_grid.add_theme_constant_override("v_separation", 4)
	container.add_child(limits_grid)

	var min_label = Label.new()
	min_label.text = "Min:"
	min_label.custom_minimum_size = Vector2(50, 0)
	min_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	limits_grid.add_child(min_label)

	var min_spin: Range = _create_constraint_spin(float(existing.get("min", 0.0)))
	limits_grid.add_child(min_spin)

	var max_label = Label.new()
	max_label.text = "Max:"
	max_label.custom_minimum_size = Vector2(50, 0)
	max_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	limits_grid.add_child(max_label)

	var max_spin: Range = _create_constraint_spin(float(existing.get("max", 0.0)))
	limits_grid.add_child(max_spin)

	_set_constraint_spin_enabled(min_spin, enable_check.button_pressed)
	_set_constraint_spin_enabled(max_spin, enable_check.button_pressed)

	enable_check.toggled.connect(func(pressed):
		_set_constraint_spin_enabled(min_spin, pressed)
		_set_constraint_spin_enabled(max_spin, pressed)
	)

	dialog.confirmed.connect(func():
		if enable_check.button_pressed:
			_local_manager.set_constraints(current_node, var_name, min_spin.value, max_spin.value)
		else:
			_local_manager.clear_constraints(current_node, var_name)
		refresh()
		dialog.queue_free()
	)
	dialog.canceled.connect(func(): dialog.queue_free())
	add_child(dialog)
	dialog.popup_centered()

func _gui_input(event):
	# Click anywhere on panel to prevent clicks from passing through
	if event is InputEventMouseButton:
		accept_event()

func _create_constraint_spin(default_value: float) -> Range:
	return LimitSpinFactory.create(default_value)

func _set_constraint_spin_enabled(spin: Range, enabled: bool):
	LimitSpinFactory.set_enabled(spin, enabled)
