@tool
extends VBoxContainer

const VariableText = preload("res://addons/gdlink/editor/variables/variable_text.gd")

## Global Variables Panel
## UI for managing GDLink global variables

signal variable_changed(var_name: String, value: Variant)
signal variable_deleted(var_name: String)
signal variable_renamed(old_name: String, new_name: String, value: Variant)

var variables_list: ItemList
var add_button: Button
var delete_button: Button
var move_up_button: Button
var move_down_button: Button
var debug_button: Button
var add_section_toggle: Button
var add_section_content: VBoxContainer
var name_edit: LineEdit
var type_option: OptionButton
var value_edit: LineEdit
var value_row: HBoxContainer
var array_editor_box: VBoxContainer
var array_text_edit: TextEdit
var narration_editor_box: VBoxContainer
var narration_text_edit: TextEdit
var narration_preview: RichTextLabel
var timer_box: VBoxContainer
var timer_mode_option: OptionButton
var timer_format_option: OptionButton
var timer_duration_spin: Range
var timer_elapsed_spin: Range
var timer_running_box: CheckBox
var timer_paused_box: CheckBox
var constraints_box: VBoxContainer
var constraints_toggle: CheckBox
var min_enable_box: CheckBox
var min_spin: Range
var max_enable_box: CheckBox
var max_spin: Range
var editing_var_name: String = ""

# Available variable types
const VAR_TYPES = ["Float", "Integer", "Boolean", "String", "Narration", "Narration Group", "Vector2", "Vector3",
		"Vector4", "Color", "Array", "Timer", "Transform2D", "Transform3D"]
const GlobalVariablesManagerClass = preload("res://addons/gdlink/editor/global_variables_manager.gd")
const LimitSpinFactory = preload("res://addons/gdlink/editor/variables/limit_spin_factory.gd")
const TIMER_TYPE := "Timer"
const NARRATION_TYPE := "Narration"

func _save_global_variables(all_vars: Dictionary) -> void:
	var persistent := all_vars.duplicate(true)
	GlobalVariablesManagerClass._strip_reserved_runtime_variables(persistent)
	ProjectSettings.set_setting("gdlink/global_variables", persistent)
	ProjectSettings.save()

func _ready():
	name = "GlobalVariablesPanel"
	custom_minimum_size = Vector2(0, 300)

	# Title label
	var title_label = Label.new()
	title_label.text = "Global Variables"
	title_label.add_theme_font_size_override("font_size", 14)
	add_child(title_label)

	# Separator
	var sep1 = HSeparator.new()
	add_child(sep1)

	# Add new variable section
	add_section_toggle = Button.new()
	add_section_toggle.text = "− Add New Variable"
	add_section_toggle.alignment = HORIZONTAL_ALIGNMENT_LEFT
	add_section_toggle.flat = true
	add_section_toggle.tooltip_text = "Collapse or expand the add/edit variable form"
	add_section_toggle.pressed.connect(_on_add_section_toggle_pressed)
	add_child(add_section_toggle)

	add_section_content = VBoxContainer.new()
	add_child(add_section_content)

	# Name input
	var name_hbox = HBoxContainer.new()
	var name_label = Label.new()
	name_label.text = "Name:"
	name_label.custom_minimum_size = Vector2(80, 0)
	name_hbox.add_child(name_label)
	name_edit = LineEdit.new()
	name_edit.placeholder_text = "player_health"
	name_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	name_hbox.add_child(name_edit)
	add_section_content.add_child(name_hbox)

	# Type selection
	var type_hbox = HBoxContainer.new()
	var type_label = Label.new()
	type_label.text = "Type:"
	type_label.custom_minimum_size = Vector2(80, 0)
	type_hbox.add_child(type_label)
	type_option = OptionButton.new()
	for var_type in VAR_TYPES:
		type_option.add_item(var_type)
	type_option.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	type_option.item_selected.connect(_on_type_changed)
	type_hbox.add_child(type_option)
	add_section_content.add_child(type_hbox)

	# Default value input
	var value_hbox = HBoxContainer.new()
	value_row = value_hbox
	var value_label = Label.new()
	value_label.text = "Default:"
	value_label.custom_minimum_size = Vector2(80, 0)
	value_hbox.add_child(value_label)
	value_edit = LineEdit.new()
	value_edit.placeholder_text = "0.0"
	value_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	value_hbox.add_child(value_edit)
	add_section_content.add_child(value_hbox)

	array_editor_box = VBoxContainer.new()
	array_editor_box.name = "ArrayEditorBox"
	array_editor_box.visible = false
	var array_label = Label.new()
	array_label.text = "Array:"
	array_label.custom_minimum_size = Vector2(80, 0)
	array_editor_box.add_child(array_label)
	array_text_edit = TextEdit.new()
	array_text_edit.name = "ArrayTextEdit"
	array_text_edit.placeholder_text = "[0, 1, \"res://audio.wav\", \"text\"]"
	array_text_edit.custom_minimum_size = Vector2(0, 96)
	array_text_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	array_text_edit.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	array_editor_box.add_child(array_text_edit)
	add_section_content.add_child(array_editor_box)

	narration_editor_box = VBoxContainer.new()
	narration_editor_box.visible = false
	var narration_toolbar = HBoxContainer.new()
	var narration_label = Label.new()
	narration_label.text = "Narration:"
	narration_label.custom_minimum_size = Vector2(80, 0)
	narration_toolbar.add_child(narration_label)
	var narration_buttons := {
		"B": ["[b]", "[/b]"],
		"I": ["[i]", "[/i]"],
		"U": ["[u]", "[/u]"],
		"Color": ["[color=yellow]", "[/color]"],
		"Size": ["[font_size=24]", "[/font_size]"]
	}
	for button_text in narration_buttons.keys():
		var tag_button = Button.new()
		tag_button.text = button_text
		tag_button.tooltip_text = "Insert " + button_text + " BBCode"
		var tags: Array = narration_buttons[button_text]
		tag_button.pressed.connect(func(): _insert_narration_tag(tags[0], tags[1]))
		narration_toolbar.add_child(tag_button)
	narration_editor_box.add_child(narration_toolbar)
	narration_text_edit = TextEdit.new()
	narration_text_edit.placeholder_text = "Hello {player_name}!\n[b]BBCode[/b] is supported."
	narration_text_edit.custom_minimum_size = Vector2(0, 120)
	narration_text_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	narration_text_edit.text_changed.connect(_on_narration_text_changed)
	narration_editor_box.add_child(narration_text_edit)

	var narration_preview_label := Label.new()
	narration_preview_label.text = "Preview:"
	narration_preview_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	narration_editor_box.add_child(narration_preview_label)

	narration_preview = RichTextLabel.new()
	narration_preview.bbcode_enabled = true
	narration_preview.fit_content = true
	narration_preview.custom_minimum_size = Vector2(0, 48)
	narration_preview.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	narration_editor_box.add_child(narration_preview)

	add_section_content.add_child(narration_editor_box)

	timer_box = VBoxContainer.new()
	timer_box.visible = false
	add_section_content.add_child(timer_box)

	var timer_mode_row = HBoxContainer.new()
	var timer_mode_label = Label.new()
	timer_mode_label.text = "Timer Mode:"
	timer_mode_label.custom_minimum_size = Vector2(80, 0)
	timer_mode_row.add_child(timer_mode_label)
	timer_mode_option = OptionButton.new()
	timer_mode_option.add_item("Count Up")
	timer_mode_option.add_item("Count Down")
	timer_mode_option.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	timer_mode_row.add_child(timer_mode_option)
	timer_box.add_child(timer_mode_row)

	var timer_format_row = HBoxContainer.new()
	var timer_format_label = Label.new()
	timer_format_label.text = "Format:"
	timer_format_label.custom_minimum_size = Vector2(80, 0)
	timer_format_row.add_child(timer_format_label)
	timer_format_option = OptionButton.new()
	for option in ["Raw Milliseconds", "Seconds", "MM:SS", "MM:SS.mmm", "HH:MM:SS"]:
		timer_format_option.add_item(option)
	timer_format_option.select(2)
	timer_format_option.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	timer_format_row.add_child(timer_format_option)
	timer_box.add_child(timer_format_row)

	var timer_duration_row = HBoxContainer.new()
	timer_duration_row.name = "TimerDurationRow"
	var timer_duration_label = Label.new()
	timer_duration_label.text = "Duration:"
	timer_duration_label.custom_minimum_size = Vector2(80, 0)
	timer_duration_row.add_child(timer_duration_label)
	timer_duration_spin = LimitSpinFactory.create(10.0)
	timer_duration_spin.min_value = 0.0
	timer_duration_spin.max_value = 36000.0
	timer_duration_spin.step = 0.1
	timer_duration_row.add_child(timer_duration_spin)
	timer_box.add_child(timer_duration_row)

	var timer_elapsed_row = HBoxContainer.new()
	var timer_elapsed_label = Label.new()
	timer_elapsed_label.text = "Elapsed:"
	timer_elapsed_label.custom_minimum_size = Vector2(80, 0)
	timer_elapsed_row.add_child(timer_elapsed_label)
	timer_elapsed_spin = LimitSpinFactory.create(0.0)
	timer_elapsed_spin.min_value = 0.0
	timer_elapsed_spin.max_value = 36000.0
	timer_elapsed_spin.step = 0.1
	timer_elapsed_row.add_child(timer_elapsed_spin)
	timer_box.add_child(timer_elapsed_row)

	var timer_state_row = HBoxContainer.new()
	timer_running_box = CheckBox.new()
	timer_running_box.text = "Running"
	timer_state_row.add_child(timer_running_box)
	timer_paused_box = CheckBox.new()
	timer_paused_box.text = "Paused"
	timer_state_row.add_child(timer_paused_box)
	timer_box.add_child(timer_state_row)

	timer_mode_option.item_selected.connect(func(index: int):
		timer_duration_row.visible = index == 1
	)

	# Constraints section (only applies to Float/Integer)
	constraints_box = VBoxContainer.new()
	constraints_toggle = CheckBox.new()
	constraints_toggle.text = "Enable Min/Max (Float/Integer only)"
	constraints_toggle.toggled.connect(_on_constraints_toggled)
	constraints_box.add_child(constraints_toggle)

	var min_row = HBoxContainer.new()
	min_enable_box = CheckBox.new()
	min_enable_box.text = "Min"
	min_enable_box.custom_minimum_size = Vector2(80, 0)
	min_enable_box.toggled.connect(func(_pressed): _update_constraints_inputs_state())
	min_row.add_child(min_enable_box)
	min_spin = LimitSpinFactory.create(0.0)
	min_row.add_child(min_spin)
	constraints_box.add_child(min_row)

	var max_row = HBoxContainer.new()
	max_enable_box = CheckBox.new()
	max_enable_box.text = "Max"
	max_enable_box.custom_minimum_size = Vector2(80, 0)
	max_enable_box.toggled.connect(func(_pressed): _update_constraints_inputs_state())
	max_row.add_child(max_enable_box)
	max_spin = LimitSpinFactory.create(0.0)
	max_row.add_child(max_spin)
	constraints_box.add_child(max_row)
	add_section_content.add_child(constraints_box)

	# Add button
	add_button = Button.new()
	add_button.text = "Add Variable"
	add_button.pressed.connect(_on_add_pressed)
	add_section_content.add_child(add_button)

	# Info label
	var info_label = Label.new()
	info_label.text = "Saved to Project Settings"
	info_label.add_theme_font_size_override("font_size", 9)
	info_label.modulate = Color(0.6, 0.6, 0.6)
	add_section_content.add_child(info_label)

	# Separator
	var sep2 = HSeparator.new()
	add_child(sep2)

	# Variables list
	var list_label = Label.new()
	list_label.text = "Existing Variables:"
	add_child(list_label)

	variables_list = ItemList.new()
	variables_list.custom_minimum_size = Vector2(0, 150)
	variables_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	variables_list.item_selected.connect(_on_variable_selected)
	add_child(variables_list)

	var list_actions = HBoxContainer.new()
	add_child(list_actions)

	move_up_button = Button.new()
	move_up_button.text = "^"
	move_up_button.tooltip_text = "Move selected variable up"
	move_up_button.pressed.connect(func(): _move_selected_variable(-1))
	list_actions.add_child(move_up_button)

	move_down_button = Button.new()
	move_down_button.text = "v"
	move_down_button.tooltip_text = "Move selected variable down"
	move_down_button.pressed.connect(func(): _move_selected_variable(1))
	list_actions.add_child(move_down_button)

	debug_button = Button.new()
	debug_button.text = "Debug"
	debug_button.toggle_mode = true
	debug_button.tooltip_text = "Watch selected global variable in the Visual Debug Console"
	var debug_icon = get_theme_icon("Debug", "EditorIcons")
	if debug_icon:
		debug_button.icon = debug_icon
		debug_button.text = ""
		debug_button.custom_minimum_size = Vector2(28, 0)
	debug_button.toggled.connect(_on_debug_selected_toggled)
	list_actions.add_child(debug_button)

	delete_button = Button.new()
	delete_button.text = "Delete Selected"
	delete_button.pressed.connect(_on_delete_pressed)
	delete_button.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	list_actions.add_child(delete_button)

	# Load existing variables
	refresh_list()
	_on_type_changed(type_option.selected)

func _format_variable_tooltip(var_name: String, var_data: Variant) -> String:
	var var_type := "Unknown"
	var value: Variant = ""
	var has_limits := false
	var min_value := "-"
	var max_value := "-"
	if var_data is Dictionary:
		var_type = str(var_data.get("type", "Unknown"))
		value = var_data.get("value", "")
		has_limits = var_data.has("min") or var_data.has("max")
		min_value = str(var_data.get("min", "-"))
		max_value = str(var_data.get("max", "-"))
	else:
		value = var_data
		var_type = type_string(typeof(value))
	var lines := PackedStringArray([
		"Global variable: %s" % var_name,
		"Type: %s" % var_type,
		"Value: %s" % VariableText.preview(value)
	])
	if has_limits:
		lines.append("Limits: %s .. %s" % [min_value, max_value])
	if var_data is Dictionary and bool(var_data.get("debug", false)):
		lines.append("Debug: watched")
	return "\n".join(lines)

func _parse_array_literal(text: String) -> Array:
	return VariableText.parse_array_literal(text)

## Refresh the variables list from ProjectSettings
func refresh_list():
	var selected_name := ""
	var selected_items := variables_list.get_selected_items()
	if selected_items.size() > 0:
		selected_name = str(variables_list.get_item_metadata(selected_items[0]))
	variables_list.clear()

	if not ProjectSettings.has_setting("gdlink/global_variables"):
		_update_reorder_buttons()
		return

	var all_vars = ProjectSettings.get_setting("gdlink/global_variables")
	if not (all_vars is Dictionary):
		_update_reorder_buttons()
		return

	for var_name in all_vars.keys():
		var var_data = all_vars[var_name]
		var debug_prefix := "[Debug] " if var_data is Dictionary and bool(var_data.get("debug", false)) else ""
		var display_text = "%s%s (%s) = %s" % [debug_prefix, var_name, var_data.get("type", "Unknown"),
				VariableText.preview(var_data.get("value", ""))]
		if var_data.has("min") or var_data.has("max"):
			var display_min = str(var_data.get("min", "-"))
			var display_max = str(var_data.get("max", "-"))
			display_text += " [" + display_min + " .. " + display_max + "]"
		variables_list.add_item(display_text)
		var item_index := variables_list.item_count - 1
		variables_list.set_item_metadata(item_index, var_name)
		variables_list.set_item_tooltip(item_index, _format_variable_tooltip(str(var_name), var_data))
		if str(var_name) == selected_name:
			variables_list.select(item_index)
	_update_reorder_buttons()

## Called when a variable is selected in the list
func _on_variable_selected(index: int):
	_update_reorder_buttons()
	var var_name = variables_list.get_item_metadata(index)
	editing_var_name = str(var_name)

	if ProjectSettings.has_setting("gdlink/global_variables"):
		var all_vars = ProjectSettings.get_setting("gdlink/global_variables")
		if all_vars.has(var_name):
			var data = all_vars[var_name]
			var type_str = data.get("type", "String")
			if type_str == "Speech":
				type_str = NARRATION_TYPE
			if debug_button:
				debug_button.set_pressed_no_signal(bool(data.get("debug", false)))

			# Populate inputs
			name_edit.text = var_name
			if type_str == TIMER_TYPE:
				var timer_value: Dictionary = GlobalVariablesManagerClass.normalize_timer_value(data.get("value", {}))
				timer_mode_option.select(1 if timer_value.get("mode", "Count Up") == "Count Down" else 0)
				_select_timer_format(str(timer_value.get("format", "MM:SS")))
				timer_duration_spin.value = float(timer_value.get("duration_seconds", 10.0))
				timer_elapsed_spin.value = float(timer_value.get("elapsed_seconds", 0.0))
				timer_running_box.button_pressed = bool(timer_value.get("running", false))
				timer_paused_box.button_pressed = bool(timer_value.get("paused", false))
			elif type_str == NARRATION_TYPE or type_str == "Speech":
				narration_text_edit.text = str(data.get("value", ""))
				_on_narration_text_changed()
				value_edit.text = ""
			elif type_str == "Narration Group":
				var lines_val = data.get("value", [])
				if lines_val is Array:
					narration_text_edit.text = JSON.stringify(lines_val, "  ")
				else:
					narration_text_edit.text = str(lines_val)
				_on_narration_text_changed()
				value_edit.text = ""
			elif type_str == "Array":
				array_text_edit.text = VariableText.edit_text(data.get("value", []), type_str)
				value_edit.text = ""
				narration_text_edit.text = ""
				_on_narration_text_changed()
			else:
				value_edit.text = VariableText.edit_text(data.get("value", ""), type_str)
				array_text_edit.text = ""
				narration_text_edit.text = ""
				_on_narration_text_changed()

			# Select type
			for i in range(type_option.item_count):
				if type_option.get_item_text(i) == type_str:
					type_option.selected = i
					break
			_on_type_changed(type_option.selected)
			_set_add_section_collapsed(false)

			if data.has("min") or data.has("max"):
				constraints_toggle.button_pressed = true
				if data.has("min"):
					min_enable_box.button_pressed = true
					min_spin.value = float(data.get("min", 0.0))
				else:
					min_enable_box.button_pressed = false
					min_spin.value = 0.0
				if data.has("max"):
					max_enable_box.button_pressed = true
					max_spin.value = float(data.get("max", 0.0))
				else:
					max_enable_box.button_pressed = false
					max_spin.value = 0.0
			else:
				constraints_toggle.button_pressed = false
				min_enable_box.button_pressed = false
				max_enable_box.button_pressed = false
				min_spin.value = 0.0
				max_spin.value = 0.0
			_update_constraints_inputs_state()

			add_button.text = "Update Variable"
			add_button.modulate = Color(0.8, 1.0, 0.8) # Light green tint

func _get_selected_variable_name() -> String:
	var selected_items := variables_list.get_selected_items()
	if selected_items.size() == 0:
		return ""
	return str(variables_list.get_item_metadata(selected_items[0]))

func _on_debug_selected_toggled(pressed: bool) -> void:
	var var_name := _get_selected_variable_name()
	if var_name.is_empty():
		if debug_button:
			debug_button.set_pressed_no_signal(false)
		return
	if not ProjectSettings.has_setting("gdlink/global_variables"):
		return
	var all_vars = ProjectSettings.get_setting("gdlink/global_variables")
	if not (all_vars is Dictionary) or not all_vars.has(var_name):
		return
	var data = all_vars[var_name]
	if not (data is Dictionary):
		data = {"type": type_string(typeof(data)), "value": data}
	if pressed:
		data["debug"] = true
	else:
		data.erase("debug")
	all_vars[var_name] = data
	_save_global_variables(all_vars)
	refresh_list()

func _update_reorder_buttons():
	if not move_up_button or not move_down_button:
		return
	var selected = variables_list.get_selected_items()
	var has_selection := selected.size() > 0
	move_up_button.disabled = not has_selection or selected[0] <= 0
	move_down_button.disabled = not has_selection or selected[0] >= variables_list.item_count - 1
	if debug_button and has_selection:
		var var_name := str(variables_list.get_item_metadata(selected[0]))
		var all_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
		var data = all_vars.get(var_name, {}) if all_vars is Dictionary else {}
		debug_button.set_pressed_no_signal(data is Dictionary and bool(data.get("debug", false)))
	elif debug_button:
		debug_button.set_pressed_no_signal(false)

func _move_selected_variable(delta: int):
	var selected = variables_list.get_selected_items()
	if selected.size() == 0:
		return
	var selected_index := int(selected[0])
	var var_name := str(variables_list.get_item_metadata(selected_index))
	if not ProjectSettings.has_setting("gdlink/global_variables"):
		return
	var all_vars = ProjectSettings.get_setting("gdlink/global_variables")
	if not (all_vars is Dictionary) or not all_vars.has(var_name):
		return
	var keys: Array = all_vars.keys()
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
		reordered[key] = all_vars[key]
	_save_global_variables(reordered)
	_sync_global_variables_manager()
	refresh_list()
	variables_list.select(new_index)
	_update_reorder_buttons()
	var entry: Dictionary = reordered[var_name]
	variable_changed.emit(var_name, entry.get("value", null))

func _sync_global_variables_manager():
	var manager := get_node_or_null("/root/GDLinkGlobals")
	if manager and manager.has_method("load_from_project_settings"):
		manager.load_from_project_settings()

## Delete the selected variable
func _on_delete_pressed():
	var selected = variables_list.get_selected_items()
	if selected.size() == 0:
		push_warning("No variable selected")
		return

	var var_name = variables_list.get_item_metadata(selected[0])

	if ProjectSettings.has_setting("gdlink/global_variables"):
		var all_vars = ProjectSettings.get_setting("gdlink/global_variables")
		if all_vars.has(var_name):
			all_vars.erase(var_name)
			_save_global_variables(all_vars)
			variable_deleted.emit(str(var_name))

	refresh_list()

	# Clear inputs upon delete
	editing_var_name = ""
	name_edit.text = ""
	value_edit.text = ""
	array_text_edit.text = ""
	narration_text_edit.text = ""
	_on_narration_text_changed()
	timer_mode_option.select(0)
	_select_timer_format("MM:SS")
	timer_duration_spin.value = 10.0
	timer_elapsed_spin.value = 0.0
	timer_running_box.button_pressed = false
	timer_paused_box.button_pressed = false
	add_button.text = "Add Variable"
	add_button.modulate = Color.WHITE
	constraints_toggle.button_pressed = false
	if min_enable_box:
		min_enable_box.button_pressed = false
	if min_spin:
		min_spin.value = 0.0
	if max_enable_box:
		max_enable_box.button_pressed = false
	if max_spin:
		max_spin.value = 0.0
	_update_constraints_inputs_state()

## Add or Update a global variable
func _on_add_pressed():
	var var_name = name_edit.text.strip_edges()
	if var_name.is_empty():
		push_warning("Variable name cannot be empty")
		return

	# Load or create setting
	var all_vars = {}
	if ProjectSettings.has_setting("gdlink/global_variables"):
		all_vars = ProjectSettings.get_setting("gdlink/global_variables")

	var old_name: String = editing_var_name
	var is_rename: bool = old_name != "" and old_name != var_name and all_vars.has(old_name)

	var is_update: bool = all_vars.has(var_name)

	var var_type = VAR_TYPES[type_option.selected]
	var value_str = _get_value_input_text(var_type)
	var default_value = _parse_value(value_str, var_type)

	var entry = {
		"type": var_type,
		"value": default_value
	}
	var constraints = _collect_constraints_payload(var_type)
	for key in constraints.keys():
		entry[key] = constraints[key]
	if is_rename:
		all_vars.erase(old_name)
	all_vars[var_name] = entry

	_save_global_variables(all_vars)

	if is_rename:
		variable_renamed.emit(old_name, var_name, default_value)
	elif is_update:
		variable_changed.emit(var_name, default_value)
	else:
		variable_changed.emit(var_name, default_value)

	# Clear inputs
	editing_var_name = ""
	name_edit.text = ""
	value_edit.text = ""
	array_text_edit.text = ""
	narration_text_edit.text = ""
	_on_narration_text_changed()
	timer_mode_option.select(0)
	_select_timer_format("MM:SS")
	timer_duration_spin.value = 10.0
	timer_elapsed_spin.value = 0.0
	timer_running_box.button_pressed = false
	timer_paused_box.button_pressed = false
	add_button.text = "Add Variable"
	add_button.modulate = Color.WHITE
	if not constraints_toggle.button_pressed:
		if min_enable_box:
			min_enable_box.button_pressed = false
		if min_spin:
			min_spin.value = 0.0
		if max_enable_box:
			max_enable_box.button_pressed = false
		if max_spin:
			max_spin.value = 0.0

	# Refresh list
	refresh_list()

## Parse the value string based on variable type
func _parse_value(value_str: String, var_type: String) -> Variant:
	match var_type:
		"Float":
			return float(value_str) if not value_str.is_empty() else 0.0
		"Integer":
			return int(value_str) if not value_str.is_empty() else 0
		"Boolean":
			return value_str.to_lower() in ["true", "1", "yes"]
		"String", "Speech", NARRATION_TYPE:
			return value_str
		"Narration Group":
			# Authored as JSON array of strings: ["line one", "line two"]
			if value_str.strip_edges().begins_with("["):
				var json := JSON.new()
				if json.parse(value_str) == OK and json.data is Array:
					var out: Array = []
					for v in json.data:
						out.append(str(v))
					return out
			# Fallback: split on newlines
			var lines: Array = []
			for line in value_str.split("\n", false):
				lines.append(line)
			return lines
		"Vector2":
			var parts = value_str.split(",")
			if parts.size() >= 2:
				return Vector2(float(parts[0]), float(parts[1]))
			return Vector2.ZERO
		"Vector3":
			var parts = value_str.split(",")
			if parts.size() >= 3:
				return Vector3(float(parts[0]), float(parts[1]), float(parts[2]))
			return Vector3.ZERO
		"Vector4":
			var parts = value_str.split(",")
			if parts.size() >= 4:
				return Vector4(float(parts[0]), float(parts[1]), float(parts[2]), float(parts[3]))
			return Vector4(0, 0, 0, 1)
		"Color":
			var clean := value_str.strip_edges()
			if clean.is_empty():
				return Color.WHITE
			var parsed = GDLinkEditorGraph.parse_value(clean)
			if parsed is Color:
				return parsed
			if clean.begins_with("#") or Color.html_is_valid(clean):
				return Color.html(clean)
			var parts = clean.replace("Color(", "").replace(")", "").split(",")
			if parts.size() >= 3:
				return Color(float(parts[0]), float(parts[1]), float(parts[2]), float(parts[3]) if parts.size() >= 4 else 1.0)
			push_warning(("Color value '%s' could not be parsed; using white. Expected Color(r, g, b, a) or #RRGGBBAA.")
					% value_str)
			return Color.WHITE
		"Array":
			return _parse_array_literal(value_str)
		"Transform2D":
			if value_str.strip_edges().is_empty():
				return Transform2D.IDENTITY
			var parsed_2d = GDLinkEditorGraph.parse_value(value_str)
			if parsed_2d is Transform2D:
				return parsed_2d
			push_warning(("Transform2D value '%s' could not be parsed; using IDENTITY. Expected: Transform2D(xx, xy, yx, yy, "
					+ "ox, oy)") % value_str)
			return Transform2D.IDENTITY
		"Transform3D":
			if value_str.strip_edges().is_empty():
				return Transform3D.IDENTITY
			var parsed_3d = GDLinkEditorGraph.parse_value(value_str)
			if parsed_3d is Transform3D:
				return parsed_3d
			push_warning(("Transform3D value '%s' could not be parsed; using IDENTITY. Expected: "
					+ "Transform3D(basis_xx..basis_zz, origin_x, origin_y, origin_z) — 12 floats.") % value_str)
			return Transform3D.IDENTITY
		"Timer":
			var timer_value: Dictionary = GlobalVariablesManagerClass.normalize_timer_value(
				{
					"mode": timer_mode_option.get_item_text(timer_mode_option.selected),
					"format": timer_format_option.get_item_text(timer_format_option.selected),
					"duration_seconds": float(timer_duration_spin.value),
					"elapsed_seconds": float(timer_elapsed_spin.value),
					"running": timer_running_box.button_pressed,
					"paused": timer_paused_box.button_pressed
				}
			)
			return timer_value
	return null

## Toggle constraint UI depending on the selected type
func _on_type_changed(index: int):
	if not type_option:
		return
	var selected_type = type_option.get_item_text(index)
	if value_row:
		value_row.visible = (selected_type != TIMER_TYPE and selected_type != NARRATION_TYPE
				and selected_type != "Narration Group" and selected_type != "Array")
	if array_editor_box:
		array_editor_box.visible = selected_type == "Array"
	if narration_editor_box:
		narration_editor_box.visible = selected_type == NARRATION_TYPE or selected_type == "Narration Group"
	if narration_text_edit:
		if selected_type == "Narration Group":
			narration_text_edit.placeholder_text = ("[\n  \"Line 1: Hello {PlayerName}!\",\n  \"Line 2: [b]BBCode[/b] "
					+ "supported.\"\n]")
		else:
			narration_text_edit.placeholder_text = "Hello {player_name}!\n[b]BBCode[/b] is supported."
	if timer_box:
		timer_box.visible = selected_type == TIMER_TYPE
		var duration_row := timer_box.get_node("TimerDurationRow")
		duration_row.visible = timer_mode_option.selected == 1 if timer_mode_option else false
	if value_edit:
		match selected_type:
			"Transform2D":
				value_edit.placeholder_text = "Identity: position (0, 0), rotation 0 deg, scale (1, 1)"
				value_edit.tooltip_text = "Leave blank for Identity. Advanced: Transform2D(xx, xy, yx, yy, ox, oy)."
			"Transform3D":
				value_edit.placeholder_text = "Identity: origin (0, 0, 0), rotation 0 deg, scale (1, 1, 1)"
				value_edit.tooltip_text = "Leave blank for Identity. Advanced: Transform3D(12 floats: basis then origin)."
			"Vector2":
				value_edit.placeholder_text = "Vector2(0, 0)"
			"Vector3":
				value_edit.placeholder_text = "Vector3(0, 0, 0)"
			"Vector4":
				value_edit.placeholder_text = "Vector4(0, 0, 0, 1)"
			"Color":
				value_edit.placeholder_text = "Color(1, 1, 1, 1)"
			"Array":
				value_edit.placeholder_text = "[0, 1, \"res://audio.wav\", \"text\"]"
			"Boolean":
				value_edit.placeholder_text = "true / false"
			_:
				value_edit.placeholder_text = "0.0"
	if not _constraints_supported(selected_type):
		constraints_toggle.button_pressed = false
		if min_spin:
			min_spin.value = 0.0
		if min_enable_box:
			min_enable_box.button_pressed = false
		if max_spin:
			max_spin.value = 0.0
		if max_enable_box:
			max_enable_box.button_pressed = false
	_update_constraints_inputs_state()

func _get_value_input_text(var_type: String) -> String:
	if (var_type == NARRATION_TYPE or var_type == "Speech" or var_type == "Narration Group") and narration_text_edit:
		return narration_text_edit.text
	if var_type == "Array" and array_text_edit:
		return array_text_edit.text
	return value_edit.text if value_edit else ""

func _insert_narration_tag(open_tag: String, close_tag: String):
	if not narration_text_edit:
		return
	if narration_text_edit.has_selection():
		var selected = narration_text_edit.get_selected_text()
		narration_text_edit.insert_text_at_caret(open_tag + selected + close_tag)
	else:
		narration_text_edit.insert_text_at_caret(open_tag + close_tag)
		var caret_col = narration_text_edit.get_caret_column()
		narration_text_edit.set_caret_column(caret_col - close_tag.length())
	narration_text_edit.grab_focus()
	_on_narration_text_changed()

func _on_narration_text_changed():
	if narration_preview and narration_text_edit:
		narration_preview.text = narration_text_edit.text

func _select_timer_format(format: String) -> void:
	if not timer_format_option:
		return
	for i in range(timer_format_option.item_count):
		if timer_format_option.get_item_text(i) == format:
			timer_format_option.select(i)
			return
	timer_format_option.select(2)

func _constraints_supported(var_type: String) -> bool:
	return var_type in ["Float", "Integer"]

func _collect_constraints_payload(var_type: String) -> Dictionary:
	var payload := {}
	if not constraints_toggle or not constraints_toggle.button_pressed:
		return payload
	if not _constraints_supported(var_type):
		return payload
	if min_spin and min_enable_box and min_enable_box.button_pressed:
		payload["min"] = _constraint_value(min_spin, var_type)
	if max_spin and max_enable_box and max_enable_box.button_pressed:
		payload["max"] = _constraint_value(max_spin, var_type)
	return payload

func _constraint_value(spin: Range, var_type: String) -> Variant:
	if not spin:
		return null
	return int(spin.value) if var_type == "Integer" else float(spin.value)

func _on_constraints_toggled(_pressed: bool):
	_update_constraints_inputs_state()

func _on_add_section_toggle_pressed():
	_set_add_section_collapsed(add_section_content.visible)

func _set_add_section_collapsed(collapsed: bool):
	if add_section_content:
		add_section_content.visible = not collapsed
	if add_section_toggle:
		add_section_toggle.text = "+ Add New Variable" if collapsed else "− Add New Variable"

func _update_constraints_inputs_state():
	if not constraints_box or not constraints_toggle or not min_spin or not max_spin or not type_option:
		return
	var type_str = type_option.get_item_text(type_option.selected)
	var allow_constraints = _constraints_supported(type_str)
	constraints_box.visible = allow_constraints
	constraints_toggle.disabled = not allow_constraints
	var section_enabled = allow_constraints and constraints_toggle.button_pressed
	if min_enable_box:
		min_enable_box.disabled = not section_enabled
	if max_enable_box:
		max_enable_box.disabled = not section_enabled
	var min_enabled = section_enabled and min_enable_box and min_enable_box.button_pressed
	var max_enabled = section_enabled and max_enable_box and max_enable_box.button_pressed
	LimitSpinFactory.set_enabled(min_spin, min_enabled)
	LimitSpinFactory.set_enabled(max_spin, max_enabled)
