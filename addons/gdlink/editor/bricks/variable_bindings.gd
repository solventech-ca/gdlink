@tool
extends "res://addons/gdlink/editor/bricks/property_control_base.gd"

## Variable pickers, array indices and value/variable binding rows.
var _variable_name_cache: Dictionary = {}

func clear_cache() -> void:
	_variable_name_cache.clear()

func cache_size() -> int:
	return _variable_name_cache.size()

func _get_variable_name_cache_key(scope: String) -> String:
	var node_id := 0
	if _f.selected_object and is_instance_valid(_f.selected_object):
		node_id = _f.selected_object.get_instance_id()
	return "%s|%d" % [scope, node_id]

func get_available_variable_names(scope: String) -> Array:
	var cache_key := _get_variable_name_cache_key(scope)
	if _variable_name_cache.has(cache_key):
		return _variable_name_cache[cache_key]

	var names: Array = []
	if scope == "Global":
		var global_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
		if global_vars is Dictionary:
			names = global_vars.keys()
		if not names.has("_system_time"):
			names.append("_system_time")
	elif _f.selected_object and is_instance_valid(_f.selected_object):
		var local_vars: Dictionary = _f.selected_object.get_meta("local_variables", {})
		names = local_vars.keys()
	names.sort()
	_variable_name_cache[cache_key] = names
	return names

func _get_variable_value(scope: String, var_name: String) -> Variant:
	var clean_name := _normalize_variable_reference_name(var_name)
	if clean_name.is_empty():
		return null
	if scope == "Global":
		if clean_name == "_system_time":
			var globals = (_f.selected_object.get_node_or_null("/root/GDLinkGlobals")
					if _f.selected_object and is_instance_valid(_f.selected_object) else null)
			if globals and globals.has_method("get_variable"):
				return globals.get_variable(clean_name)
			return {}
		var global_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
		if global_vars is Dictionary and global_vars.has(clean_name):
			var entry = global_vars[clean_name]
			if entry is Dictionary:
				return entry.get("value", null)
			return entry
	elif _f.selected_object and is_instance_valid(_f.selected_object):
		var local_vars: Dictionary = _f.selected_object.get_meta("local_variables", {})
		if local_vars.has(clean_name):
			return local_vars[clean_name]
	return null

func _is_variable_array(scope: String, var_name: String) -> bool:
	return _get_variable_value(scope, var_name) is Array

func _get_variable_picker_scope(config: Dictionary, props: Dictionary) -> String:
	var fixed_scope := str(config.get("variable_scope_fixed", ""))
	if fixed_scope != "":
		return fixed_scope
	var scope_property := str(config.get("variable_scope_property", ""))
	if scope_property != "":
		return str(props.get(scope_property, "Local"))
	return "Local"

func _normalize_variable_reference_name(raw_value: String) -> String:
	var value := raw_value.strip_edges()
	if value.begins_with("[Missing] "):
		value = value.trim_prefix("[Missing] ").strip_edges()
	if value.begins_with("(Select variable)") or value.begins_with("(No "):
		return ""
	return value

func populate_variable_picker(control: OptionButton, current_value: String, config: Dictionary,
		props: Dictionary) -> void:
	if control == null:
		return

	var scope := _get_variable_picker_scope(config, props)
	var names := get_available_variable_names(scope)
	control.clear()
	control.add_item("(Select variable)")
	control.set_item_metadata(0, "")

	var selected_index := 0
	var current_text := _normalize_variable_reference_name(current_value)
	var item_index := 1
	for var_name in names:
		var text := str(var_name)
		control.add_item(text)
		control.set_item_metadata(item_index, text)
		if text == current_text:
			selected_index = item_index
		item_index += 1

	if current_text != "" and selected_index == 0:
		control.add_item("[Missing] " + current_text)
		control.set_item_metadata(item_index, current_text)
		selected_index = item_index
	elif names.is_empty():
		control.add_item("(No %s vars)" % scope.to_lower())
		control.set_item_metadata(item_index, "")

	control.selected = selected_index

func create_variable_picker(prop_name: String, config: Dictionary, value,
		brick_properties: Dictionary) -> OptionButton:
	var control := OptionButton.new()
	control.custom_minimum_size.x = 110
	control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	control.set_meta("property_name", prop_name)
	control.set_meta("is_variable_picker", true)
	control.set_meta("variable_picker_config", config.duplicate(true))
	populate_variable_picker(control, str(value), config, brick_properties)

	control.get_popup().about_to_popup.connect(func():
		var node = control.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		var props := brick_properties
		if node:
			props = node.properties
		_f.clear_variable_picker_cache()
		populate_variable_picker(control, str(props.get(prop_name, "")), config, props)
	)

	return control

func create_direct_variable_debug_button(prop_name: String, brick_properties: Dictionary) -> Button:
	var debug_enabled := bool(brick_properties.get(prop_name + "_var_debug", false))
	var dbg_btn := Button.new()
	dbg_btn.name = prop_name + "_DirectDbgBtn"
	dbg_btn.toggle_mode = true
	dbg_btn.button_pressed = debug_enabled
	dbg_btn.tooltip_text = "Log this exact variable field when the brick reads or writes it"
	dbg_btn.custom_minimum_size = Vector2(22, 22)
	dbg_btn.set_meta("is_variable_debug_button", true)
	dbg_btn.set_meta("property_name", prop_name)
	_apply_vl_button_style(dbg_btn, Color(0.7, 0.45, 0.2))
	if Engine.is_editor_hint():
		var editor_base = EditorInterface.get_base_control()
		if editor_base:
			var bug_icon = editor_base.get_theme_icon("Debug", "EditorIcons")
			if bug_icon:
				dbg_btn.icon = bug_icon
				dbg_btn.text = ""
			else:
				dbg_btn.text = "!"
	else:
		dbg_btn.text = "!"
	return dbg_btn

func _resolve_variable_picker_property_name(control: OptionButton) -> String:
	var prop_name := str(control.get_meta("property_name", ""))
	if prop_name != "":
		return prop_name
	if control.name.ends_with("_VarInput"):
		return control.name.trim_suffix("_VarInput") + "_var_name"
	return ""

func _refresh_array_index_control_for_picker(control: OptionButton, props: Dictionary) -> void:
	if not control.get_meta("has_array_index_selector", false):
		return
	var index_prop := str(control.get_meta("array_index_property_name", ""))
	if index_prop.is_empty():
		return
	var index_spin: Control = control.get_meta("array_index_spin", null)
	var index_label: Control = control.get_meta("array_index_label", null)
	if not index_spin:
		return
	var picker_prop := _resolve_variable_picker_property_name(control)
	var selected_var := str(props.get(picker_prop, ""))
	if selected_var.is_empty() and control.selected >= 0:
		selected_var = str(control.get_item_metadata(control.selected))
	var config := control.get_meta("variable_picker_config", {})
	var scope := _get_variable_picker_scope(config, props)
	var base_prop := picker_prop.trim_suffix("_var_name") if picker_prop.ends_with("_var_name") else picker_prop
	var show_index := bool(props.get(base_prop + "_var_mode", true)) and _is_variable_array(scope, selected_var)
	index_spin.visible = show_index
	if index_label:
		index_label.visible = show_index
	if index_spin is Range:
		(index_spin as Range).value = int(props.get(index_prop, (index_spin as Range).value))

func refresh_variable_picker_controls(content: Control, props: Dictionary) -> void:
	_f.clear_variable_picker_cache()
	var nodes_to_visit: Array = []
	nodes_to_visit.append_array(content.get_children())
	var safety := 0

	while nodes_to_visit.size() > 0:
		safety += 1
		if safety > 2000:
			break

		var node: Node = nodes_to_visit.pop_front()
		if node is OptionButton and node.get_meta("is_variable_picker", false):
			var prop_name := _resolve_variable_picker_property_name(node)
			var config := node.get_meta("variable_picker_config", {})
			populate_variable_picker(node, str(props.get(prop_name, "")), config, props)
			_refresh_array_index_control_for_picker(node, props)
			continue
		if node is Button and node.get_meta("is_variable_debug_button", false):
			var prop_name := str(node.get_meta("property_name", ""))
			node.button_pressed = bool(props.get(prop_name + "_var_debug", false))
			continue

		if node is Container:
			nodes_to_visit.append_array(node.get_children())

func add_variable_binding_ui(container: Container, prop_name: String, direct_control: Control,
		brick_properties: Dictionary, overflow_row: Container = null) -> void:
	var var_mode = brick_properties.get(prop_name + "_var_mode", false)
	var var_scope = brick_properties.get(prop_name + "_var_scope", false)
	var var_name_val = brick_properties.get(prop_name + "_var_name", "")
	var var_debug = brick_properties.get(prop_name + "_var_debug", false)
	var picker_config := {"variable_scope_fixed": "Global" if var_scope else "Local"}
	var selected_scope := "Global" if var_scope else "Local"
	var array_index_prop := prop_name + "_var_index"
	var index_var_mode := bool(brick_properties.get(array_index_prop + "_var_mode", false))
	var index_var_scope := bool(brick_properties.get(array_index_prop + "_var_scope", false))
	var index_var_name := str(brick_properties.get(array_index_prop + "_var_name", ""))
	var initial_is_array := _is_variable_array(selected_scope, str(var_name_val))

	# Variable picker (hidden when var_mode is false)
	var var_input = OptionButton.new()
	var_input.name = prop_name + "_VarInput"
	var_input.custom_minimum_size.x = 110
	var_input.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var_input.visible = var_mode
	var_input.set_meta("is_variable_picker", true)
	var_input.set_meta("property_name", prop_name + "_var_name")
	var_input.set_meta("variable_picker_config", picker_config.duplicate(true))
	var_input.set_meta("has_array_index_selector", true)
	var_input.set_meta("array_index_property_name", array_index_prop)
	populate_variable_picker(var_input, str(var_name_val), picker_config, {"scope": selected_scope})

	var idx_label = Label.new()
	idx_label.name = prop_name + "_VarIndexLabel"
	idx_label.text = "Idx"
	idx_label.tooltip_text = "Array element index used when the selected variable is an Array"
	idx_label.visible = var_mode and initial_is_array

	var idx_spin = _create_spin_slider()
	idx_spin.name = prop_name + "_VarIndex"
	idx_spin.min_value = 0
	idx_spin.max_value = 999999
	idx_spin.step = 1
	idx_spin.rounded = true
	idx_spin.value = int(brick_properties.get(array_index_prop, 0))
	idx_spin.custom_minimum_size.x = 52
	idx_spin.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
	idx_spin.visible = var_mode and initial_is_array
	idx_spin.set_meta("property_name", array_index_prop)
	idx_spin.set_meta("is_vl_control", true)
	_set_spin_property(idx_spin, "hide_slider", true)
	var_input.set_meta("array_index_label", idx_label)
	var_input.set_meta("array_index_spin", idx_spin)

	var idx_v_btn = Button.new()
	idx_v_btn.name = prop_name + "_VarIndexVBtn"
	idx_v_btn.text = "V"
	idx_v_btn.toggle_mode = true
	idx_v_btn.button_pressed = index_var_mode
	idx_v_btn.tooltip_text = "Bind this array index to an Integer variable"
	idx_v_btn.custom_minimum_size = Vector2(22, 22)
	idx_v_btn.visible = var_mode and initial_is_array
	idx_v_btn.set_meta("is_vl_control", true)
	_apply_vl_button_style(idx_v_btn, Color(0.5, 0.3, 0.7))

	var idx_var_picker_config := {"variable_scope_fixed": "Global" if index_var_scope else "Local"}
	var idx_var_input = OptionButton.new()
	idx_var_input.name = prop_name + "_VarIndexVarInput"
	idx_var_input.custom_minimum_size.x = 92
	idx_var_input.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	idx_var_input.visible = var_mode and initial_is_array and index_var_mode
	idx_var_input.set_meta("is_variable_picker", true)
	idx_var_input.set_meta("property_name", array_index_prop + "_var_name")
	idx_var_input.set_meta("variable_picker_config", idx_var_picker_config.duplicate(true))
	idx_var_input.set_meta("is_vl_control", true)
	populate_variable_picker(idx_var_input, index_var_name, idx_var_picker_config,
			{"scope": "Global" if index_var_scope else "Local"})

	var idx_l_btn = Button.new()
	idx_l_btn.name = prop_name + "_VarIndexLBtn"
	idx_l_btn.text = "G" if index_var_scope else "L"
	idx_l_btn.toggle_mode = true
	idx_l_btn.button_pressed = index_var_scope
	idx_l_btn.tooltip_text = "L = Local index variable, G = Global index variable"
	idx_l_btn.custom_minimum_size = Vector2(22, 22)
	idx_l_btn.visible = var_mode and initial_is_array and index_var_mode
	idx_l_btn.set_meta("is_vl_control", true)
	_apply_vl_button_style(idx_l_btn, Color(0.3, 0.5, 0.3))

	var refresh_idx_controls := func(props: Dictionary):
		var scope := "Global" if bool(props.get(prop_name + "_var_scope", false)) else "Local"
		var show := bool(props.get(prop_name + "_var_mode", false)) and _is_variable_array(scope,
				str(props.get(prop_name + "_var_name", "")))
		var idx_bound := bool(props.get(array_index_prop + "_var_mode", false))
		idx_label.visible = show
		idx_spin.visible = show and not idx_bound
		idx_v_btn.visible = show
		idx_var_input.visible = show and idx_bound
		idx_l_btn.visible = show and idx_bound

	# V button (toggle variable mode)
	var v_btn = Button.new()
	v_btn.name = prop_name + "_VBtn"
	v_btn.text = "V"
	v_btn.toggle_mode = true
	v_btn.button_pressed = var_mode
	v_btn.tooltip_text = "Toggle variable binding"
	v_btn.custom_minimum_size = Vector2(22, 22)
	_apply_vl_button_style(v_btn, Color(0.5, 0.3, 0.7))

	# L/G button (scope toggle)
	var l_btn = Button.new()
	l_btn.name = prop_name + "_LBtn"
	l_btn.text = "G" if var_scope else "L"
	l_btn.toggle_mode = true
	l_btn.button_pressed = var_scope
	l_btn.tooltip_text = "L = Local variable, G = Global variable"
	l_btn.custom_minimum_size = Vector2(22, 22)
	l_btn.visible = var_mode
	_apply_vl_button_style(l_btn, Color(0.3, 0.5, 0.3))

	# Variable-specific debug button
	var dbg_btn = Button.new()
	dbg_btn.name = prop_name + "_DbgBtn"
	dbg_btn.toggle_mode = true
	dbg_btn.button_pressed = var_debug
	dbg_btn.tooltip_text = "Log this exact variable binding when the brick resolves it"
	dbg_btn.custom_minimum_size = Vector2(22, 22)
	dbg_btn.visible = var_mode
	_apply_vl_button_style(dbg_btn, Color(0.7, 0.45, 0.2))
	if Engine.is_editor_hint():
		var editor_base = EditorInterface.get_base_control()
		if editor_base:
			var bug_icon = editor_base.get_theme_icon("Debug", "EditorIcons")
			if bug_icon:
				dbg_btn.icon = bug_icon
				dbg_btn.text = ""
			else:
				dbg_btn.text = "!"
	else:
		dbg_btn.text = "!"

	# Hide direct control if in var mode
	if var_mode:
		direct_control.visible = false

	# When overflow_row is provided (scalar V/L stacked layout), the var_input/L/dbg
	# controls live in the overflow_row and are shown/hidden as a unit by V toggle.
	# Force individual visibility TRUE so the parent row alone gates them - otherwise
	# the children stay hidden (initialized to var_mode=false above) even when the
	# row itself becomes visible, producing an empty binding row.
	# When overflow_row is null (the vector path), per-item visibility is used directly.
	if overflow_row != null:
		var_input.visible = true
		l_btn.visible = true
		dbg_btn.visible = true
	else:
		var_input.visible = var_mode
		l_btn.visible = var_mode
		dbg_btn.visible = var_mode

	# Self-contained signal handling - traverse up to find brick GraphNode
	v_btn.toggled.connect(func(pressed):
		var node = v_btn.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[prop_name + "_var_mode"] = pressed
			node.properties = props
			direct_control.visible = not pressed
			# Stacked scalar layout: find the BindingRow by navigating up to the
			# VLWrapper parent and looking for the sibling by name.  Avoids
			# GDScript closure-capture issues with typed Container parameters.
			# Path: v_btn -> container (HBoxContainer) -> vl_wrapper (is_vl_wrapper)
			#             -> sibling child named "<prop>_BindingRow"
			var bind_value_row := v_btn.get_parent()  # the value HBoxContainer
			var bind_wrapper := bind_value_row.get_parent() if is_instance_valid(bind_value_row) else null
			if bind_wrapper and bind_wrapper.get_meta("is_vl_wrapper", false):
				var bind_row := bind_wrapper.get_node_or_null(prop_name + "_BindingRow")
				if bind_row:
					bind_row.visible = pressed
					var bind_props = node.properties
					var bind_scope := "Global" if bool(bind_props.get(prop_name + "_var_scope", false)) else "Local"
					var bind_var_name := str(bind_props.get(prop_name + "_var_name", ""))
					var bind_show_index: bool = pressed and _is_variable_array(bind_scope, bind_var_name)
					idx_label.visible = bind_show_index
					idx_spin.visible = bind_show_index and not bool(bind_props.get(array_index_prop + "_var_mode", false))
					idx_v_btn.visible = bind_show_index
					idx_var_input.visible = bind_show_index and bool(bind_props.get(array_index_prop + "_var_mode", false))
					idx_l_btn.visible = bind_show_index and bool(bind_props.get(array_index_prop + "_var_mode", false))
					# reset_size() lets GraphNode auto-expand to fit the newly visible
					# binding_row. DO NOT call enforce_brick_width here - it captures
					# brick.size.y before layout has updated and defers a set that clamps
					# height back to the old value (clip_contents=true hides the row).
					# The brick's resized signal fires after layout settles and re-clamps
					# width correctly using the new height.
					node.reset_size()
					_f.brick_resized.emit(node)
					_f.property_changed.emit(node)
					return
			# Inline path (vector axis_groups - no VLWrapper parent):
			var_input.visible = pressed
			l_btn.visible = pressed
			dbg_btn.visible = pressed
			var inline_scope := "Global" if bool(props.get(prop_name + "_var_scope", false)) else "Local"
			var inline_show_index: bool = pressed and _is_variable_array(inline_scope, str(props.get(prop_name + "_var_name",
					"")))
			idx_label.visible = inline_show_index
			idx_spin.visible = inline_show_index and not bool(props.get(array_index_prop + "_var_mode", false))
			idx_v_btn.visible = inline_show_index
			idx_var_input.visible = inline_show_index and bool(props.get(array_index_prop + "_var_mode", false))
			idx_l_btn.visible = inline_show_index and bool(props.get(array_index_prop + "_var_mode", false))
			_f.property_changed.emit(node)
	)

	l_btn.toggled.connect(func(pressed):
		l_btn.text = "G" if pressed else "L"
		var node = l_btn.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[prop_name + "_var_scope"] = pressed
			node.properties = props
			var scope_config := {"variable_scope_fixed": "Global" if pressed else "Local"}
			var_input.set_meta("variable_picker_config", scope_config.duplicate(true))
			populate_variable_picker(var_input, str(props.get(prop_name + "_var_name", "")), scope_config,
					{"scope": "Global" if pressed else "Local"})
			_refresh_array_index_control_for_picker(var_input, props)
			refresh_idx_controls.call(props)
			_f.property_changed.emit(node)
	)

	var_input.item_selected.connect(func(index):
		var node = var_input.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[prop_name + "_var_name"] = var_input.get_item_metadata(index)
			node.properties = props
			_refresh_array_index_control_for_picker(var_input, props)
			refresh_idx_controls.call(props)
			_f.property_changed.emit(node)
	)

	idx_v_btn.toggled.connect(func(pressed):
		var node = idx_v_btn.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[array_index_prop + "_var_mode"] = pressed
			node.properties = props
			refresh_idx_controls.call(props)
			_f.property_changed.emit(node)
	)

	idx_l_btn.toggled.connect(func(pressed):
		idx_l_btn.text = "G" if pressed else "L"
		var node = idx_l_btn.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[array_index_prop + "_var_scope"] = pressed
			node.properties = props
			var scope_config := {"variable_scope_fixed": "Global" if pressed else "Local"}
			idx_var_input.set_meta("variable_picker_config", scope_config.duplicate(true))
			populate_variable_picker(idx_var_input, str(props.get(array_index_prop + "_var_name", "")), scope_config,
					{"scope": "Global" if pressed else "Local"})
			_f.property_changed.emit(node)
	)

	idx_var_input.item_selected.connect(func(index):
		var node = idx_var_input.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[array_index_prop + "_var_name"] = idx_var_input.get_item_metadata(index)
			node.properties = props
			_f.property_changed.emit(node)
	)

	idx_spin.value_changed.connect(func(new_value):
		var node = idx_spin.get_parent()
		while node and not (node is GraphNode):
			node = node.get_parent()
		if node:
			var props = node.properties
			props[array_index_prop] = int(new_value)
			node.properties = props
			_f.property_changed.emit(node)
	)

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

	v_btn.set_meta("is_vl_control", true)
	var_input.set_meta("is_vl_control", true)
	l_btn.set_meta("is_vl_control", true)
	dbg_btn.set_meta("is_vl_control", true)

	# V always inline in the value row; overflow controls go to the second row if provided
	container.add_child(v_btn)
	if overflow_row != null:
		overflow_row.add_child(var_input)
		overflow_row.add_child(idx_label)
		overflow_row.add_child(idx_spin)
		overflow_row.add_child(idx_v_btn)
		overflow_row.add_child(idx_var_input)
		overflow_row.add_child(idx_l_btn)
		overflow_row.add_child(l_btn)
		overflow_row.add_child(dbg_btn)
	else:
		container.add_child(var_input)
		container.add_child(idx_label)
		container.add_child(idx_spin)
		container.add_child(idx_v_btn)
		container.add_child(idx_var_input)
		container.add_child(idx_l_btn)
		container.add_child(l_btn)
		container.add_child(dbg_btn)

func _apply_vl_button_style(btn: Button, accent_color: Color) -> void:
	var font_size = max(10, int(11 / _f.editor_scale))
	btn.add_theme_font_size_override("font_size", font_size)
	var style_off = StyleBoxFlat.new()
	style_off.bg_color = Color(0.2, 0.2, 0.2)
	style_off.set_corner_radius_all(2)
	style_off.content_margin_left = 2
	style_off.content_margin_right = 2
	style_off.content_margin_top = 1
	style_off.content_margin_bottom = 1
	btn.add_theme_stylebox_override("normal", style_off)
	var style_hover = style_off.duplicate()
	style_hover.bg_color = Color(0.28, 0.28, 0.28)
	btn.add_theme_stylebox_override("hover", style_hover)
	var style_on = StyleBoxFlat.new()
	style_on.bg_color = accent_color.darkened(0.3)
	style_on.border_color = accent_color
	style_on.set_border_width_all(1)
	style_on.set_corner_radius_all(2)
	style_on.content_margin_left = 1
	style_on.content_margin_right = 1
	style_on.content_margin_top = 0
	style_on.content_margin_bottom = 0
	btn.add_theme_stylebox_override("pressed", style_on)
	var style_on_hover = style_on.duplicate()
	style_on_hover.bg_color = accent_color.darkened(0.2)
	btn.add_theme_stylebox_override("hover_pressed", style_on_hover)

## Refresh V/L binding button states and control visibility from properties dict.
func refresh_vl_binding_state(content: Control, props: Dictionary) -> void:
	# Find all V/L controls recursively
	var nodes_to_visit: Array = []
	nodes_to_visit.append_array(content.get_children())
	var safety = 0

	while nodes_to_visit.size() > 0:
		safety += 1
		if safety > 2000:
			break

		var node: Node = nodes_to_visit.pop_front()

		if node.get_meta("is_vl_control", false):
			var ctrl_name: String = node.name
			# V button: {prop}_VBtn
			if ctrl_name.ends_with("_VBtn"):
				var prop_name = ctrl_name.trim_suffix("_VBtn")
				var var_mode = props.get(prop_name + "_var_mode", false)
				if node is Button:
					node.button_pressed = var_mode
				# Find sibling direct control and var input to toggle visibility
				var parent = node.get_parent()
				if parent:
					var var_input = parent.find_child(prop_name + "_VarInput", false, false)
					var l_btn = parent.find_child(prop_name + "_LBtn", false, false)
					var dbg_btn = parent.find_child(prop_name + "_DbgBtn", false, false)
					if var_input:
						var_input.visible = var_mode
					if l_btn:
						l_btn.visible = var_mode
					if dbg_btn:
						dbg_btn.visible = var_mode
					# Hide/show the direct control (first non-label, non-VL child)
					for sibling in parent.get_children():
						if sibling is Label:
							continue
						if sibling.get_meta("is_vl_control", false):
							continue
						# This is the direct value control
						sibling.visible = not var_mode
						break
					if parent.has_meta("vl_direct_control_name"):
						var direct_name := str(parent.get_meta("vl_direct_control_name", ""))
						if direct_name != "":
							var wrapper_parent := parent.get_parent()
							if wrapper_parent:
								var direct_control := wrapper_parent.get_node_or_null(NodePath(direct_name))
								if direct_control:
									direct_control.visible = not var_mode
			# L/G button: {prop}_LBtn
			elif ctrl_name.ends_with("_LBtn"):
				var prop_name = ctrl_name.trim_suffix("_LBtn")
				var var_scope = props.get(prop_name + "_var_scope", false)
				if node is Button:
					node.button_pressed = var_scope
					node.text = "G" if var_scope else "L"
			# Var input: {prop}_VarInput
			elif ctrl_name.ends_with("_VarInput"):
				var prop_name = ctrl_name.trim_suffix("_VarInput")
				var var_name_val = props.get(prop_name + "_var_name", "")
				if node is OptionButton:
					var config := {"variable_scope_fixed": "Global" if props.get(prop_name + "_var_scope", false) else "Local"}
					node.set_meta("variable_picker_config", config)
					populate_variable_picker(node, str(var_name_val), config,
							{"scope": "Global" if props.get(prop_name + "_var_scope", false) else "Local"})
			elif ctrl_name.ends_with("_DbgBtn"):
				var prop_name = ctrl_name.trim_suffix("_DbgBtn")
				var var_debug = props.get(prop_name + "_var_debug", false)
				if node is Button:
					node.button_pressed = var_debug
			continue

		# Recurse into containers
		if node is Container:
			nodes_to_visit.append_array(node.get_children())
