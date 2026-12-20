@tool
extends VBoxContainer

## VariablesPanel - Unified Local + Global Variables Panel
## Shows in Logic Bricks editor as a side panel

const LimitSpinFactory = preload("res://addons/gdlink/editor/variables/limit_spin_factory.gd")
const VariableTypes = preload("res://addons/gdlink/editor/variables/variable_types.gd")

signal variable_changed(scope: String, var_name: String, value: Variant)

var current_node: Node = null
var globals_manager = null

# UI Components
var local_section: VBoxContainer
var global_section: VBoxContainer
var local_list: VBoxContainer
var global_list: VBoxContainer
var local_add_button: Button
var global_add_button: Button

func _infer_variable_type(value: Variant) -> String:
	var inferred: String = VariableTypes.infer(value)
	return inferred if inferred != "" else type_string(typeof(value))

func _format_variable_tooltip(scope: String, var_name: String, value: Variant) -> String:
	var lines := PackedStringArray([
		"%s variable: %s" % [scope, var_name],
		"Type: %s" % _infer_variable_type(value),
		"Value: %s" % var_to_str(value)
	])
	return "\n".join(lines)

func _init():
	name = "VariablesPanel"
	custom_minimum_size = Vector2(250, 0)

func _ready():
	if not Engine.is_editor_hint():
		return

	# Get globals manager
	if has_node("/root/GDLinkGlobals"):
		globals_manager = get_node("/root/GDLinkGlobals")

	setup_ui()

func setup_ui():
	# Main container
	var scroll = ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(0, 200)
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	add_child(scroll)

	var content = VBoxContainer.new()
	scroll.add_child(content)

	# === LOCAL VARIABLES SECTION ===
	local_section = VBoxContainer.new()
	content.add_child(local_section)

	var local_header = PanelContainer.new()
	var local_header_style = StyleBoxFlat.new()
	local_header_style.bg_color = Color(0.2, 0.6, 0.8, 0.3)
	local_header.add_theme_stylebox_override("panel", local_header_style)
	local_section.add_child(local_header)

	var local_title = Label.new()
	local_title.text = "  LOCAL VARIABLES  "
	local_title.add_theme_font_size_override("font_size", 12)
	local_header.add_child(local_title)

	var local_node_label = Label.new()
	local_node_label.name = "LocalNodeLabel"
	local_node_label.text = "No node selected"
	local_node_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	local_section.add_child(local_node_label)

	local_list = VBoxContainer.new()
	local_list.name = "LocalList"
	local_section.add_child(local_list)

	local_add_button = Button.new()
	local_add_button.text = "+ Add Local Variable"
	local_add_button.pressed.connect(_on_add_local_variable)
	local_section.add_child(local_add_button)

	# Separator
	var separator = HSeparator.new()
	separator.custom_minimum_size = Vector2(0, 20)
	content.add_child(separator)

	# === GLOBAL VARIABLES SECTION ===
	global_section = VBoxContainer.new()
	content.add_child(global_section)

	var global_header = PanelContainer.new()
	var global_header_style = StyleBoxFlat.new()
	global_header_style.bg_color = Color(0.8, 0.6, 0.2, 0.3)
	global_header.add_theme_stylebox_override("panel", global_header_style)
	global_section.add_child(global_header)

	var global_title = Label.new()
	global_title.text = "  GLOBAL VARIABLES  "
	global_title.add_theme_font_size_override("font_size", 12)
	global_header.add_child(global_title)

	var global_info = Label.new()
	global_info.text = "(Shared across all objects)"
	global_info.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	global_section.add_child(global_info)

	global_list = VBoxContainer.new()
	global_list.name = "GlobalList"
	global_section.add_child(global_list)

	global_add_button = Button.new()
	global_add_button.text = "+ Add Global Variable"
	global_add_button.pressed.connect(_on_add_global_variable)
	global_section.add_child(global_add_button)

	# Initial refresh
	refresh_display()

func set_current_node(node: Node):
	current_node = node
	refresh_display()

func refresh_display():
	refresh_local_variables()
	refresh_global_variables()

func refresh_local_variables():
	# Clear existing
	for child in local_list.get_children():
		child.queue_free()

	# Update node label
	var node_label = local_section.get_node_or_null("LocalNodeLabel")
	if current_node and is_instance_valid(current_node):
		node_label.text = "Node: " + current_node.name

		# Get local variables
		if current_node.has_meta("local_variables"):
			var local_vars = current_node.get_meta("local_variables")
			for var_name in local_vars:
				var value = local_vars[var_name]
				add_variable_row(local_list, "Local", var_name, value)

		if local_list.get_child_count() == 0:
			var empty_label = Label.new()
			empty_label.text = "(No local variables)"
			empty_label.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))
			local_list.add_child(empty_label)
	else:
		node_label.text = "No node selected"
		var empty_label = Label.new()
		empty_label.text = "(Select a node to see local variables)"
		empty_label.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))
		local_list.add_child(empty_label)

func refresh_global_variables():
	# Clear existing
	for child in global_list.get_children():
		child.queue_free()

	if globals_manager and globals_manager.has_method("get_all_variables"):
		var global_vars = globals_manager.get_all_variables()
		for var_name in global_vars:
			var var_data = global_vars[var_name]
			var value = var_data.get("value", 0) if var_data is Dictionary else var_data
			add_variable_row(global_list, "Global", var_name, value)

		if global_list.get_child_count() == 0:
			var empty_label = Label.new()
			empty_label.text = "(No global variables)"
			empty_label.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))
			global_list.add_child(empty_label)
	else:
		var error_label = Label.new()
		error_label.text = "(Global Variables not available)"
		error_label.add_theme_color_override("font_color", Color(0.8, 0.3, 0.3))
		global_list.add_child(error_label)

func add_variable_row(parent: VBoxContainer, scope: String, var_name: String, value: Variant):
	var row = HBoxContainer.new()
	row.custom_minimum_size = Vector2(0, 28)
	var variable_tooltip := _format_variable_tooltip(scope, var_name, value)
	row.tooltip_text = variable_tooltip
	parent.add_child(row)

	# Variable name label
	var name_label = Label.new()
	name_label.text = var_name + ":"
	name_label.custom_minimum_size = Vector2(80, 0)
	name_label.tooltip_text = variable_tooltip
	row.add_child(name_label)

	# Value display/edit
	var value_edit: Control
	if value is bool:
		var checkbox = CheckBox.new()
		checkbox.button_pressed = value
		checkbox.toggled.connect(func(new_value):
			_on_variable_changed(scope, var_name, new_value)
		)
		value_edit = checkbox
	elif value is int or value is float:
		var spinbox = LimitSpinFactory.create_compact()
		spinbox.custom_minimum_size = Vector2(80, 0)
		spinbox.min_value = -999999
		spinbox.max_value = 999999
		spinbox.step = 1 if value is int else 0.1
		spinbox.value = value
		spinbox.value_changed.connect(func(new_value):
			_on_variable_changed(scope, var_name, new_value)
		)
		value_edit = spinbox
	else:
		var line_edit = LineEdit.new()
		line_edit.custom_minimum_size = Vector2(80, 0)
		line_edit.text = str(value)
		line_edit.text_changed.connect(func(new_text):
			_on_variable_changed(scope, var_name, new_text)
		)
		value_edit = line_edit

	value_edit.tooltip_text = variable_tooltip
	row.add_child(value_edit)

	# Delete button
	var delete_btn = Button.new()
	delete_btn.text = "x"
	delete_btn.custom_minimum_size = Vector2(24, 0)
	delete_btn.tooltip_text = "Delete variable"
	delete_btn.pressed.connect(func():
		_on_delete_variable(scope, var_name)
	)
	row.add_child(delete_btn)

func _on_variable_changed(scope: String, var_name: String, value: Variant):
	if scope == "Local":
		if current_node and is_instance_valid(current_node):
			if not current_node.has_meta("local_variables"):
				current_node.set_meta("local_variables", {})
			var local_vars = current_node.get_meta("local_variables")
			local_vars[var_name] = value
			current_node.set_meta("local_variables", local_vars)
	elif scope == "Global":
		if globals_manager:
			# Check if variable exists, if not create it
			if globals_manager.has_method("has_variable") and not globals_manager.has_variable(var_name):
				if globals_manager.has_method("create_variable"):
					var var_type = "Float" if (value is float or value is int) else "String"
					globals_manager.create_variable(var_name, var_type, value)
			elif globals_manager.has_method("set_variable"):
				globals_manager.set_variable(var_name, value)

	variable_changed.emit(scope, var_name, value)

func _on_delete_variable(scope: String, var_name: String):
	if scope == "Local":
		if current_node and is_instance_valid(current_node):
			if current_node.has_meta("local_variables"):
				var local_vars = current_node.get_meta("local_variables")
				local_vars.erase(var_name)
				current_node.set_meta("local_variables", local_vars)
				refresh_local_variables()
	elif scope == "Global":
		if globals_manager and globals_manager.has_method("delete_variable"):
			globals_manager.delete_variable(var_name)
			refresh_global_variables()

func _on_add_local_variable():
	if not current_node or not is_instance_valid(current_node):
		push_warning("No node selected")
		return

	# Create dialog
	var dialog = AcceptDialog.new()
	dialog.title = "Add Local Variable"
	dialog.dialog_text = "Variable Name:"

	var vbox = VBoxContainer.new()
	dialog.add_child(vbox)

	var name_edit = LineEdit.new()
	name_edit.placeholder_text = "variable_name"
	vbox.add_child(name_edit)

	var value_label = Label.new()
	value_label.text = "Initial Value (number):"
	vbox.add_child(value_label)

	var value_edit = LimitSpinFactory.create_compact()
	value_edit.min_value = -999999
	value_edit.max_value = 999999
	value_edit.value = 0
	vbox.add_child(value_edit)

	dialog.confirmed.connect(func():
		var var_name = name_edit.text.strip_edges()
		if var_name.is_empty():
			push_warning("Variable name cannot be empty")
			return

		if not current_node.has_meta("local_variables"):
			current_node.set_meta("local_variables", {})
		var local_vars = current_node.get_meta("local_variables")
		local_vars[var_name] = value_edit.value
		current_node.set_meta("local_variables", local_vars)
		refresh_local_variables()
		dialog.queue_free()
	)

	dialog.canceled.connect(func(): dialog.queue_free())

	add_child(dialog)
	dialog.popup_centered()

func _on_add_global_variable():
	if not globals_manager:
		push_warning("Global Variables manager not available")
		return

	# Create dialog
	var dialog = AcceptDialog.new()
	dialog.title = "Add Global Variable"
	dialog.dialog_text = "Variable Name:"

	var vbox = VBoxContainer.new()
	dialog.add_child(vbox)

	var name_edit = LineEdit.new()
	name_edit.placeholder_text = "variable_name"
	vbox.add_child(name_edit)

	var value_label = Label.new()
	value_label.text = "Initial Value (number):"
	vbox.add_child(value_label)

	var value_edit = LimitSpinFactory.create_compact()
	value_edit.min_value = -999999
	value_edit.max_value = 999999
	value_edit.value = 0
	vbox.add_child(value_edit)

	dialog.confirmed.connect(func():
		var var_name = name_edit.text.strip_edges()
		if var_name.is_empty():
			push_warning("Variable name cannot be empty")
			return

		if globals_manager.has_method("create_variable"):
			globals_manager.create_variable(var_name, "Float", value_edit.value)
			refresh_global_variables()
		dialog.queue_free()
	)

	dialog.canceled.connect(func(): dialog.queue_free())

	add_child(dialog)
	dialog.popup_centered()

func _process(_delta):
	if Engine.is_editor_hint() and is_visible_in_tree():
		# Auto-refresh during play mode to show real-time values
		if Engine.get_process_frames() % 30 == 0:  # Every 30 frames
			refresh_display()
