@tool
extends "res://addons/gdlink/editor/bricks/property_control_base.gd"

## Build a property row and restore values after loading, undo and redo.
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const VariableBindings = preload("res://addons/gdlink/editor/bricks/variable_bindings.gd")
var bindings: VariableBindings

func _init(factory) -> void:
	super(factory)
	bindings = VariableBindings.new(factory)

func _get_available_variable_names(scope: String) -> Array:
	return bindings.get_available_variable_names(scope)

func _refresh_variable_picker_controls(content: Control, props: Dictionary) -> void:
	bindings.refresh_variable_picker_controls(content, props)

func refresh_vl_binding_state(content: Control, props: Dictionary) -> void:
	bindings.refresh_vl_binding_state(content, props)

func refresh_state_option_controls(content: Control) -> void:
	if not content:
		return
	var state_labels := _get_state_option_labels()
	var state_values := _get_state_option_values()
	var nodes_to_visit: Array = [content]
	var safety := 0
	while nodes_to_visit.size() > 0:
		safety += 1
		if safety > 2000:
			break
		var node: Node = nodes_to_visit.pop_front()
		var option_prop_name := str(node.get_meta("property_name", ""))
		if option_prop_name.is_empty() and node.get_parent() and node.get_parent().has_meta("property_name"):
			option_prop_name = str(node.get_parent().get_meta("property_name", ""))
		if node is OptionButton and option_prop_name == "state_index" and node.get_meta("uses_option_metadata", false):
			var current_value = 0
			if node.selected >= 0:
				current_value = node.get_item_metadata(node.selected)
			node.clear()
			for i in range(state_labels.size()):
				node.add_item(str(state_labels[i]))
				node.set_item_metadata(i, state_values[i])
				if str(state_values[i]) == str(current_value):
					node.selected = i
			continue
		if node is Container:
			nodes_to_visit.append_array(node.get_children())

func _get_state_option_values() -> Array:
	var values: Array = []
	for i in range(30):
		values.append(i)
	return values

## The project's InputMap actions (Project Settings > Input Map) for the Input Action brick: the project's own actions
## first, then Godot's built-in ui_* actions. A saved action the project no longer has stays listed so it is not lost.
func _get_input_action_names(current: String) -> Array:
	var own: Array = []
	var builtin: Array = []
	for prop in ProjectSettings.get_property_list():
		var name := str(prop.get("name", ""))
		if not name.begins_with("input/"):
			continue
		var action := name.substr(6)
		if action.begins_with("ui_"):
			builtin.append(action)
		else:
			own.append(action)
	own.sort()
	builtin.sort()
	var names: Array = own + builtin
	if not current.is_empty() and not names.has(current):
		names.push_front(current)
	return names

func _get_state_option_labels() -> Array:
	var state_names: Dictionary = {}
	if _f.selected_object and is_instance_valid(_f.selected_object):
		state_names = _f.selected_object.get_meta("state_names", {})

	var labels: Array = []
	for i in range(30):
		var custom_name := ""
		if state_names.has(i):
			custom_name = str(state_names[i]).strip_edges()
		elif state_names.has(str(i)):
			custom_name = str(state_names[str(i)]).strip_edges()
		var label := "state%d" % i
		if not custom_name.is_empty():
			label += " - " + custom_name
		labels.append(label)
	return labels

func _get_state_label(state_index: int) -> String:
	var fallback := "state%d" % state_index
	if _f.selected_object == null or not is_instance_valid(_f.selected_object):
		return fallback
	var state_names = _f.selected_object.get_meta("state_names", {})
	if !(state_names is Dictionary):
		return fallback
	var custom_name := str(state_names.get(state_index, state_names.get(str(state_index), ""))).strip_edges()
	if custom_name.is_empty():
		return fallback
	return "%s (%s)" % [custom_name, fallback]

func _create_state_mask_control(prop_name: String, config: Dictionary, value) -> VBoxContainer:
	var container := VBoxContainer.new()
	container.name = "StateMaskContainer"
	container.set_meta("property_name", prop_name)
	container.tooltip_text = config.get("tooltip", "")
	container.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	var label := Label.new()
	label.text = config.get("label", prop_name) + ":"
	label.tooltip_text = container.tooltip_text
	label.autowrap_mode = TextServer.AUTOWRAP_OFF
	label.clip_text = false
	label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	label.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	container.add_child(label)

	var scroll := ScrollContainer.new()
	scroll.name = "StateMaskScroll"
	scroll.custom_minimum_size = Vector2(220, 96)
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
	container.add_child(scroll)

	var grid := GridContainer.new()
	grid.name = "StateMaskGrid"
	grid.columns = 3
	grid.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	grid.add_theme_constant_override("h_separation", 4)
	grid.add_theme_constant_override("v_separation", 4)
	scroll.add_child(grid)

	var selected_mask := int(value)
	if selected_mask == 0:
		selected_mask = int(config.get("default", 1))
	for state_index in range(30):
		var bit := 1 << state_index
		var state_button := Button.new()
		state_button.toggle_mode = true
		state_button.button_pressed = (selected_mask & bit) != 0
		state_button.text = _get_state_label(state_index)
		state_button.tooltip_text = "Allow this State gate in %s" % _get_state_label(state_index)
		state_button.set_meta("state_bit", bit)
		state_button.set_meta("is_vl_control", true)
		state_button.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		state_button.clip_text = true
		state_button.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
		_apply_state_mask_button_style(state_button)
		grid.add_child(state_button)
	return container

func _apply_state_mask_button_style(button: Button) -> void:
	var font_size = max(10, int(11 / _f.editor_scale))
	button.add_theme_font_size_override("font_size", font_size)
	button.add_theme_color_override("font_color", Color(0.72, 0.76, 0.82))
	button.add_theme_color_override("font_hover_color", Color(0.92, 0.95, 1.0))
	button.add_theme_color_override("font_pressed_color", Color(1.0, 1.0, 1.0))
	button.add_theme_color_override("font_hover_pressed_color", Color(1.0, 1.0, 1.0))

	var style_off := StyleBoxFlat.new()
	style_off.bg_color = Color(0.16, 0.17, 0.20)
	style_off.border_color = Color(0.32, 0.34, 0.40)
	style_off.set_border_width_all(1)
	style_off.set_corner_radius_all(3)
	style_off.content_margin_left = 6
	style_off.content_margin_right = 6
	style_off.content_margin_top = 3
	style_off.content_margin_bottom = 3
	button.add_theme_stylebox_override("normal", style_off)

	var style_hover := style_off.duplicate()
	style_hover.bg_color = Color(0.22, 0.24, 0.29)
	style_hover.border_color = Color(0.48, 0.55, 0.70)
	button.add_theme_stylebox_override("hover", style_hover)

	var style_selected := StyleBoxFlat.new()
	style_selected.bg_color = Color(0.12, 0.36, 0.82)
	style_selected.border_color = Color(0.64, 0.82, 1.0)
	style_selected.set_border_width_all(2)
	style_selected.set_corner_radius_all(3)
	style_selected.content_margin_left = 5
	style_selected.content_margin_right = 5
	style_selected.content_margin_top = 2
	style_selected.content_margin_bottom = 2
	button.add_theme_stylebox_override("pressed", style_selected)

	var style_selected_hover := style_selected.duplicate()
	style_selected_hover.bg_color = Color(0.18, 0.44, 0.95)
	style_selected_hover.border_color = Color(0.82, 0.92, 1.0)
	button.add_theme_stylebox_override("hover_pressed", style_selected_hover)

func _read_state_mask_control(control: Control) -> int:
	var mask := 0
	var nodes_to_visit: Array = [control]
	while not nodes_to_visit.is_empty():
		var node: Node = nodes_to_visit.pop_front()
		if node is Button and node.has_meta("state_bit") and node.button_pressed:
			mask |= int(node.get_meta("state_bit"))
		nodes_to_visit.append_array(node.get_children())
	return mask

func _on_state_mask_button_toggled(_pressed: bool, control: Control, brick: BrickNode, prop_name: String) -> void:
	_f._on_property_changed(_read_state_mask_control(control), brick, prop_name)

func _create_property_control(prop_name: String, config: Dictionary, value, brick_type: String = "",
		brick_properties: Dictionary = {}) -> Control:
	if config["type"] == "state_mask":
		return _create_state_mask_control(prop_name, config, value)

	var control: Control
	var tooltip_text = config.get("tooltip", "")

	# Toggle buttons for booleans - compact flat buttons instead of bulky checkboxes
	# Returned directly (no container/label) so they pack into a single HBox row
	if config["type"] == "bool":
		control = Button.new()
		control.toggle_mode = true
		control.button_pressed = value
		control.text = config.get("label", prop_name)
		control.set_meta("property_name", prop_name)
		if tooltip_text.is_empty():
			tooltip_text = "Enable/disable " + config.get("label", prop_name)
		control.tooltip_text = tooltip_text
		# Compact toggle style
		var font_size = max(10, int(11 / _f.editor_scale))
		control.add_theme_font_size_override("font_size", font_size)
		var style_off = StyleBoxFlat.new()
		style_off.bg_color = Color(0.22, 0.22, 0.22)
		style_off.set_corner_radius_all(2)
		style_off.content_margin_left = 6
		style_off.content_margin_right = 6
		style_off.content_margin_top = 2
		style_off.content_margin_bottom = 2
		control.add_theme_stylebox_override("normal", style_off)
		var style_hover = style_off.duplicate()
		style_hover.bg_color = Color(0.28, 0.28, 0.28)
		control.add_theme_stylebox_override("hover", style_hover)
		var style_on = StyleBoxFlat.new()
		style_on.bg_color = Color(0.2, 0.35, 0.2)
		style_on.border_color = Color(0.3, 0.6, 0.3)
		style_on.set_border_width_all(1)
		style_on.set_corner_radius_all(2)
		style_on.content_margin_left = 5
		style_on.content_margin_right = 5
		style_on.content_margin_top = 1
		style_on.content_margin_bottom = 1
		control.add_theme_stylebox_override("pressed", style_on)
		var style_on_hover = style_on.duplicate()
		style_on_hover.bg_color = Color(0.25, 0.4, 0.25)
		control.add_theme_stylebox_override("hover_pressed", style_on_hover)
		return control # Return DIRECT CONTROL (not wrapped in HBox)

	# vector3 uses an HBoxContainer so the label sits on the same line
	var is_vector3 = (config["type"] == "vector3")
	var container: Container = HBoxContainer.new()
	container.set_meta("property_name", prop_name)

	# Packed property labels:
	# If this item is part of a pack group (like "rot", "pos", "scl", "limits"),
	# the main label is kept small so the fields fit side by side.

	var pack_group = config.get("pack_group", "")
	var label = Label.new()

	if pack_group != "":
		# Compact Label for packed items
		label.text = config.get("label", prop_name) # Short text (e.g. "Min", "X")
		label.custom_minimum_size.x = float(config.get("pack_label_width", 0))
		label.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		# Add a small margin
		label.add_theme_constant_override("margin_right", int(5 / _f.editor_scale))
	else:
		# Standard Label
		# The label takes the width it needs; the input shrinks.
		label.text = config.get("label", prop_name) + ":"
		label.autowrap_mode = TextServer.AUTOWRAP_OFF
		label.clip_text = false # do not cut off text
		label.custom_minimum_size.x = 80 # Attempt alignment for short labels
		label.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN # Take minimum needed space

	label.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	container.add_child(label)


	match config["type"]:
		# "bool": handled via early return above

		"string":
			control = LineEdit.new()
			control.text = str(value)
			control.custom_minimum_size.x = 60
			if pack_group != "":
				control.expand_to_text_length = false
				control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			control.size_flags_horizontal = Control.SIZE_EXPAND_FILL # Fill available space only
			if tooltip_text.is_empty():
				tooltip_text = "Set " + config.get("label", prop_name)
		"text":
			control = TextEdit.new()
			control.text = str(value)
			control.custom_minimum_size = Vector2(50 / _f.editor_scale,
					80 / _f.editor_scale) # Shrink width to allow fit in 290px
			control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			if tooltip_text.is_empty():
				tooltip_text = "Set " + config.get("label", prop_name)
		"int":
			control = _create_spin_slider()
			# Set min/max BEFORE value to prevent clamping!
			control.min_value = config.get("min", 0)
			control.max_value = config.get("max", 10000)
			control.step = config.get("step", 1)
			control.rounded = true
			control.value = value  # Set value AFTER min/max are configured
			# Show slider only when min/max range is constrained
			_set_spin_property(control, "hide_slider", (control.max_value - control.min_value) > 10000)

			if pack_group != "":
				control.custom_minimum_size.x = 65
				control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			else:
				control.custom_minimum_size.x = 80
				control.size_flags_horizontal = Control.SIZE_FILL

			if tooltip_text.is_empty():
				tooltip_text = "Set " + config.get("label", prop_name)
		"float":
			control = _create_spin_slider()
			# Set min/max BEFORE value to prevent clamping!
			control.min_value = config.get("min", -999999.0)
			control.max_value = config.get("max", 999999.0)
			control.step = config.get("step", 0.001)
			control.allow_greater = true
			control.allow_lesser = true
			control.value = value
			# Show slider only when min/max range is constrained
			_set_spin_property(control, "hide_slider", (control.max_value - control.min_value) > 10000)

			if pack_group != "":
				control.custom_minimum_size.x = 65
				control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			else:
				control.custom_minimum_size.x = 80
				control.size_flags_horizontal = Control.SIZE_FILL

			if tooltip_text.is_empty():
				tooltip_text = "Set " + config.get("label", prop_name)

		"option":
			control = OptionButton.new()
			var options = config.get("options", [])
			var option_values = config.get("option_values", [])
			if config.get("state_options", false):
				options = _get_state_option_labels()
				option_values = _get_state_option_values()
			elif config.get("action_options", false):
				options = _get_input_action_names(str(value))
			if _f.selected_dimension == "2D" and config.has("options_2d"):
				options = config.get("options_2d", options)
				option_values = config.get("option_values_2d", option_values)
			elif _f.selected_dimension == "3D" and config.has("options_3d"):
				options = config.get("options_3d", options)
			if ((config.has("options_2d") or config.has("options_3d")) and not (option_values is Array
					and option_values.size() == options.size())):
				# A stored value this dimension does not offer (e.g. Camera Set FOV in a 2D graph) stays visible, so it is
				# not silently replaced; the runtime warns that it does nothing here.
				var stored := str(config.get("option_aliases", {}).get(str(value), str(value)))
				if _f.selected_dimension == "2D":
					stored = str(config.get("option_aliases_2d", {}).get(stored, stored))
				if not options.has(stored) and config.get("options", []).has(stored):
					options = options.duplicate()
					options.append(stored)
			var use_metadata_values: bool = option_values is Array and option_values.size() == options.size()
			if use_metadata_values:
				control.set_meta("uses_option_metadata", true)
				control.set_meta("option_value_type", config.get("option_value_type", ""))
			for i in range(options.size()):
				control.add_item(str(options[i]))
				if use_metadata_values:
					control.set_item_metadata(i, option_values[i])

			# Select current value (str() for type safety - saved data may have bool/int)
			var selected_idx = -1
			var value_str = str(value)
			value_str = str(config.get("option_aliases", {}).get(value_str, value_str))
			if _f.selected_dimension == "2D":
				value_str = str(config.get("option_aliases_2d", {}).get(value_str, value_str))  # e.g. Ray +Z casts -Y in 2D
			for i in range(options.size()):
				if use_metadata_values and str(option_values[i]) == value_str:
					selected_idx = i
					break
				if str(options[i]) == value_str:
					selected_idx = i
					break
			if selected_idx != -1:
				control.selected = selected_idx

			control.item_selected.connect(func(index):
				control.text = control.get_item_text(index)
			)
			if tooltip_text.is_empty():
				tooltip_text = "Select " + config.get("label", prop_name)

			# Special case: For Motion2D motion_type, add signal to update vector axes visibility
			if prop_name == "motion_type" and brick_type == "Motion2D":
				control.item_selected.connect(func(index: int):
					var selected_type = config["options"][index]
					# container may be inside a pack_group HBoxContainer - walk up to VBoxContainer
					var vcont = container.get_parent()
					while vcont and not (vcont is VBoxContainer):
						vcont = vcont.get_parent()
					if vcont:
						_f.visibility.update_motion_vector_axes(vcont, selected_type, brick_type)
				)
		"variable_name":
			control = bindings.create_variable_picker(prop_name, config, value, brick_properties)
			if tooltip_text.is_empty():
				tooltip_text = "Choose " + config.get("label", prop_name)
			control.tooltip_text = tooltip_text
			label.tooltip_text = tooltip_text
			container.tooltip_text = tooltip_text
			container.add_child(control)
			var dbg_btn := bindings.create_direct_variable_debug_button(prop_name, brick_properties)
			dbg_btn.toggled.connect(func(pressed):
				var node = dbg_btn.get_parent()
				while node and not (node is GraphNode):
					node = node.get_parent()
				if node:
					var props = node.properties
					props[prop_name + "_var_debug"] = pressed
					node.properties = props
					_f.property_changed.emit(node)
			)
			container.add_child(dbg_btn)
			return container
		"key_capture":
			# Inline key capture: LineEdit showing current key + "Press..." capture button
			var key_container = HBoxContainer.new()
			key_container.name = "KeyCaptureContainer"
			var key_input = LineEdit.new()
			key_input.name = "KeyInput"
			key_input.text = str(value)
			key_input.tooltip_text = tooltip_text
			key_input.editable = false
			key_input.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			key_input.set_meta("property_name", prop_name)
			key_container.add_child(key_input)

			var capture_btn = Button.new()
			capture_btn.text = "Press..."
			capture_btn.toggle_mode = true
			capture_btn.custom_minimum_size.x = 60
			capture_btn.tooltip_text = "Click then press any key to capture"
			var key_capture_script = load("res://addons/gdlink/editor/bricks/key_capture_button.gd")
			if key_capture_script:
				capture_btn.set_script(key_capture_script)
			capture_btn.connect("key_captured", func(key_name):
				key_input.text = key_name
				key_input.text_changed.emit(key_name)
			)
			key_container.add_child(capture_btn)
			control = key_container
		"color":
			control = ColorPickerButton.new()
			if value is Color:
				control.color = value
			elif value is Dictionary and value.has("r") and value.has("g") and value.has("b"):
				# Convert dictionary to Color (e.g., from saved metadata)
				control.color = Color(value["r"], value["g"], value["b"], value.get("a", 1.0))
			else:
				control.color = Color.WHITE
			control.custom_minimum_size = Vector2(60 / _f.editor_scale, 24 / _f.editor_scale)
		"vector2":
			var has_vector_vl: bool = not config.get("no_vl", false)
			# Force vertical axis stacking when per-component V/L bindings are possible.
			# Activating a binding expands each axis row by ~175 px (VarInput+L+); two axes
			# side-by-side would bust the brick's maximum width. Vertical stacking is always safe.
			var axis_layout_vertical: bool = bool(config.get("stack_axes", false)) or has_vector_vl
			var inputs_container: BoxContainer = VBoxContainer.new() if axis_layout_vertical else HBoxContainer.new()
			inputs_container.name = "Vector2Inputs"

			var vec_value = Vector2.ZERO
			if value is Vector2:
				vec_value = value
			elif value is Dictionary and value.has("x") and value.has("y"):
				vec_value = Vector2(value["x"], value["y"])

			var axis_texts_2 = ["X", "Y"]
			var spin_names = ["SpinX", "SpinY"]
			var row_names_2 = ["AxisRowX", "AxisRowY"]

			var comp_suffixes_2 = ["_x", "_y"]
			for i in range(2):
				var axis_group = HBoxContainer.new()
				axis_group.name = row_names_2[i]
				axis_group.size_flags_horizontal = Control.SIZE_EXPAND_FILL
				inputs_container.add_child(axis_group)

				var spin = _create_spin_slider()
				spin.name = spin_names[i]
				spin.tooltip_text = tooltip_text
				_set_spin_property(spin, "label", axis_texts_2[i])
				spin.min_value = -999999
				spin.max_value = 999999
				spin.step = 0.001
				_set_spin_property(spin, "hide_slider", true)
				spin.value = vec_value[i]
				spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
				spin.custom_minimum_size.x = 80
				axis_group.add_child(spin)

				# Per-component V/L binding (suppressed when no_vl is true)
				if has_vector_vl:
					bindings.add_variable_binding_ui(axis_group, prop_name + comp_suffixes_2[i], spin, brick_properties)

			if has_vector_vl:
				bindings.add_variable_binding_ui(container, prop_name, inputs_container, brick_properties)
				control = inputs_container
			else:
				control = inputs_container
		"vector3":
			var has_vector_vl: bool = not config.get("no_vl", false)
			# Force vertical axis stacking when per-component V/L bindings are possible.
			# Activating a binding expands each axis row by ~175 px (VarInput+L+); three axes
			# side-by-side would bust the brick's maximum width. Vertical stacking is always safe.
			var axis_layout_vertical: bool = bool(config.get("stack_axes", false)) or has_vector_vl
			var inputs_container: BoxContainer = VBoxContainer.new() if axis_layout_vertical else HBoxContainer.new()
			inputs_container.name = "Vector3Inputs"

			var vec_value: Vector3
			if value is Vector3:
				vec_value = value
			elif value is Dictionary and value.has("x") and value.has("y") and value.has("z"):
				vec_value = Vector3(value["x"], value["y"], value["z"])
			else:
				vec_value = Vector3.ZERO

			var dimension = _f.selected_dimension
			var motion_type = str(brick_properties.get("motion_type", "move"))
			var is_motion2d = (brick_type == "Motion2D" or (dimension == "2D" and brick_type == "Motion"))
			var is_motion3d = (brick_type == "Motion3D" or (dimension == "3D" and brick_type != "Motion2D"))
			var is_rotate_2d = (is_motion2d and motion_type == "rotate")

			if is_rotate_2d and abs(vec_value.z) < 0.0001:
				vec_value.z = 1.0
				brick_properties["vector"] = vec_value

			var axis_colors_3 = [Color(0.9, 0.3, 0.3), Color(0.3, 0.9, 0.3), Color(0.4, 0.4, 0.9)]
			var axis_texts_3 = ["X", "Y", "Z"]
			if is_motion2d:
				if motion_type == "rotate":
					axis_texts_3[2] = "Z Rot"
				elif motion_type == "Top-Down":
					axis_texts_3[0] = "X Move"
					axis_texts_3[1] = "Y Move"
			var row_names = ["AxisRowX", "AxisRowY", "AxisRowZ"]
			var spin_names = ["SpinX", "SpinY", "SpinZ"]

			var comp_suffixes_3 = ["_x", "_y", "_z"]
			for axis_index in range(3):
				# Each axis group: SpinSlider + V/L controls, shares width equally
				var axis_group = HBoxContainer.new()
				axis_group.name = row_names[axis_index]
				axis_group.size_flags_horizontal = Control.SIZE_EXPAND_FILL
				inputs_container.add_child(axis_group)

				var spin = _create_spin_slider()
				spin.name = spin_names[axis_index]
				spin.tooltip_text = tooltip_text
				_set_spin_property(spin, "label", axis_texts_3[axis_index])
				spin.min_value = -999999
				spin.max_value = 999999
				spin.step = 0.001
				_set_spin_property(spin, "hide_slider", true)
				spin.value = vec_value[axis_index]
				spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
				spin.custom_minimum_size.x = 80
				axis_group.add_child(spin)

				# Per-component V/L binding (suppressed when no_vl is true)
				if has_vector_vl:
					bindings.add_variable_binding_ui(axis_group, prop_name + comp_suffixes_3[axis_index], spin, brick_properties)

			_f.visibility.apply_motion_vector_axis_visibility(inputs_container, is_motion2d, is_motion3d, motion_type)
			if bool(config.get("hide_xy_in_2d", false)) and dimension == "2D":
				_f.visibility.set_axis_visibility(inputs_container, "AxisRowX", false)
				_f.visibility.set_axis_visibility(inputs_container, "AxisRowY", false)
				inputs_container.queue_sort()
			if bool(config.get("hide_z_in_2d", false)) and dimension == "2D":
				_f.visibility.set_axis_visibility(inputs_container, "AxisRowZ", false)
				inputs_container.queue_sort()

			if has_vector_vl:
				bindings.add_variable_binding_ui(container, prop_name, inputs_container, brick_properties)
			control = inputs_container
			container.add_child(control)
			container.name = "Vector3Container"

			if tooltip_text.is_empty():
				if is_motion2d:
					if motion_type == "rotate":
						tooltip_text = "Set " + config.get("label", prop_name) + " (Z) - 2D Rotation"
					else:
						tooltip_text = "Set " + config.get("label", prop_name) + " (X, Y) - 2D Mode"
				elif bool(config.get("hide_z_in_2d", false)) and dimension == "2D":
					tooltip_text = "Set " + config.get("label", prop_name) + " (X, Y) - 2D Mode"
				else:
					tooltip_text = "Set " + config.get("label", prop_name) + " (X, Y, Z)"
			label.tooltip_text = tooltip_text
			container.tooltip_text = tooltip_text
			return container
		"signal_dropdown":
			# Dynamic signal dropdown - populated from target node
			control = OptionButton.new()
			control.custom_minimum_size.x = 150
			control.set_meta("is_signal_dropdown", true)

			# Get the target node path from brick properties
			var target_path = brick_properties.get("target_node", "")
			var target_node: Node = null

			# Try to resolve the target node
			if target_path == "":
				# Empty means self - get the brick's owner (the node that has the logic)
				var editor_interface = EditorInterface if Engine.is_editor_hint() else null
				if editor_interface:
					var edited_scene = editor_interface.get_edited_scene_root()
					if edited_scene:
						# In editor, we need to find the selected object
						# This is a bit tricky - we'll populate with common Control signals as fallback
						pass
			else:
				# Try to get the node from the path
				var editor_interface = EditorInterface if Engine.is_editor_hint() else null
				if editor_interface:
					var edited_scene = editor_interface.get_edited_scene_root()
					if edited_scene:
						target_node = edited_scene.get_node_or_null(target_path)

			# Populate signals
			var signals_list = []
			if target_node:
				# Get all signals from the target node
				for sig in target_node.get_signal_list():
					var sig_name = sig["name"]
					var params = []
					for arg in sig["args"]:
						params.append(arg["name"] + ": " + str(arg["type"]))
					var param_str = "(" + ", ".join(params) + ")" if params.size() > 0 else "()"
					signals_list.append({"name": sig_name, "tooltip": sig_name + param_str})
			else:
				# Fallback: Common Control signals
				signals_list = [
					{"name": "pressed", "tooltip": "pressed() - Button clicked"},
					{"name": "toggled", "tooltip": "toggled(bool) - Toggle state changed"},
					{"name": "text_changed", "tooltip": "text_changed(String) - Text modified"},
					{"name": "value_changed", "tooltip": "value_changed(float) - Value modified"},
					{"name": "item_selected", "tooltip": "item_selected(int) - Item selected"},
					{"name": "mouse_entered", "tooltip": "mouse_entered() - Mouse over"},
					{"name": "mouse_exited", "tooltip": "mouse_exited() - Mouse left"},
					{"name": "focus_entered", "tooltip": "focus_entered() - Gained focus"},
					{"name": "focus_exited", "tooltip": "focus_exited() - Lost focus"}
				]

			# Add signals to dropdown
			control.add_item("(Select Signal)", 0)
			control.set_item_metadata(0, "")
			var selected_index := 0
			var current_signal := str(value).strip_edges()
			for i in range(signals_list.size()):
				var sig_data = signals_list[i]
				var signal_name := str(sig_data["name"])
				control.add_item(signal_name, i + 1)
				control.set_item_metadata(i + 1, signal_name)
				control.set_item_tooltip(i + 1, sig_data["tooltip"])
				if signal_name == current_signal:
					selected_index = i + 1

			if current_signal != "" and selected_index == 0:
				control.add_item("[Missing] " + current_signal)
				var missing_index: int = control.item_count - 1
				control.set_item_metadata(missing_index, current_signal)
				control.set_item_tooltip(missing_index, "Saved signal is not currently available on the target node.")
				selected_index = missing_index
			control.selected = selected_index

			if tooltip_text.is_empty():
				tooltip_text = "Select a signal to listen to. Populate 'Target Node' first for accurate signal list."
			control.tooltip_text = tooltip_text
			label.tooltip_text = tooltip_text
			container.tooltip_text = tooltip_text
			container.add_child(control)
			return container

	if not tooltip_text.is_empty():
		control.tooltip_text = tooltip_text
		label.tooltip_text = tooltip_text
		container.tooltip_text = tooltip_text
	container.add_child(control)

	# V/L binding for eligible literal types (int/float/string/color).
	# Layout:
	#   VLWrapper (VBoxContainer, NO property_name - BFS recurses into it)
	#     Row 1: container  [Label | SpinBox/LineEdit | V]   <- V button stays inline
	#     Row 2: binding_row [var_input | L | dbg]           <- shown only while V active
	#
	# The caller (load_bricks) sets property_name on the returned control; we tag
	# vl_wrapper with "is_vl_wrapper" so the caller skips setting property_name on it
	# (property_name is already on the inner container).
	if (config["type"] in ["int", "float", "string", "color"] or (config["type"] == "bool" and bool(config.get("allow_vl",
			false)))) and not config.get("no_vl", false):
		var var_mode = brick_properties.get(prop_name + "_var_mode", false)
		var vl_wrapper := VBoxContainer.new()
		vl_wrapper.name = prop_name + "_VLWrapper"
		vl_wrapper.set_meta("is_vl_wrapper", true)
		vl_wrapper.add_theme_constant_override("separation", 1)
		vl_wrapper.add_child(container)           # row 1 - label + value control + V inline
		var binding_row := HBoxContainer.new()
		binding_row.name = prop_name + "_BindingRow"
		binding_row.add_theme_constant_override("separation", 2)
		binding_row.visible = var_mode            # hidden until V is toggled on
		bindings.add_variable_binding_ui(container, prop_name, control, brick_properties, binding_row)
		vl_wrapper.add_child(binding_row)         # row 2 - var picker + L + dbg
		return vl_wrapper

	return container

## Update a single property control to reflect the given value.
## The control may be a direct input (Button, SpinBox) or a container (HBox with Label+Input).
func update_single_property_control(control: Control, value) -> void:
	# Direct control types (booleans returned unwrapped from BrickFactory)
	# Check OptionButton and ColorPickerButton before the generic Button/toggle_mode case.
	# Both inherit Button with toggle_mode=true; checking Button first corrupts their values.
	if control is OptionButton:
		if control.get_meta("is_variable_picker", false):
			var config := control.get_meta("variable_picker_config", {})
			bindings.populate_variable_picker(control, str(value), config, {})
			for i in range(control.item_count):
				if control.get_item_metadata(i) == value:
					control.selected = i
					break
		else:
			for i in range(control.item_count):
				if control.get_item_text(i) == str(value):
					control.selected = i
					break
		return
	if control is ColorPickerButton:
		if value is Color:
			control.color = value
		elif value is String:
			control.color = Color(value)
		return
	if control is Button and control.toggle_mode:
		control.button_pressed = value
		return
	if control is CheckBox:
		control.button_pressed = value
		return
	if control is LineEdit:
		control.text = str(value)
		return
	if control is TextEdit:
		control.text = str(value)
		return
	if control is SpinBox or control is EditorSpinSlider:
		control.value = value
		return

	# Container types — find the actual input control inside
	if control is Container:
		# Vector3/Vector2 containers
		if control.name == "Vector3Inputs":
			var vec = value if (value is Vector3) else Vector3.ZERO
			var spin_x = control.find_child("SpinX", true, false)
			var spin_y = control.find_child("SpinY", true, false)
			var spin_z = control.find_child("SpinZ", true, false)
			if spin_x: spin_x.value = vec.x
			if spin_y: spin_y.value = vec.y
			if spin_z: spin_z.value = vec.z
			return
		if control.name == "Vector2Inputs":
			var vec = value if (value is Vector2) else Vector2.ZERO
			var spin_x = control.find_child("SpinX", true, false)
			var spin_y = control.find_child("SpinY", true, false)
			if spin_x: spin_x.value = vec.x
			if spin_y: spin_y.value = vec.y
			return
		if control.name == "KeyCaptureContainer":
			var key_input = control.get_node_or_null("KeyInput")
			if key_input and key_input is LineEdit:
				key_input.text = str(value)
			return

		# Generic container (HBox with Label + input) — find first non-label, non-VL child
		for child in control.get_children():
			if child is Label:
				continue
			if child.get_meta("is_vl_control", false):
				continue
			update_single_property_control(child, value)
			return
