@tool
extends RefCounted
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## BrickFactory - Creates and manages logic brick types

signal brick_created(brick: BrickNode)
signal brick_resized(brick: BrickNode)  # Emitted when brick is minimized/expanded
signal brick_controls_ready(brick: BrickNode)  # Emitted when lazy property controls are materialized
signal property_changed(brick: BrickNode)  # Emitted when any property changes (for auto-save)
signal brick_deleted(brick: BrickNode)  # Emitted when brick is deleted via close button
signal global_requested(brick: BrickNode)  # The brick's Global button: choose the States its linked copies are in

# Editor state for dimension-aware UI
var selected_dimension: String = "3D"  # "2D" or "3D", set by LogicBricksEditor
var selected_host_context: String = "Node3D"  # "Node2D", "Node3D", or "Control"
var selected_object: Node = null

# Brick type registry
const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")
const PropertyControls = preload("res://addons/gdlink/editor/bricks/property_controls.gd")
const BrickBuilder = preload("res://addons/gdlink/editor/bricks/brick_builder.gd")
const BrickVisibility = preload("res://addons/gdlink/editor/bricks/brick_visibility.gd")
var _builder = BrickBuilder.new(self)
var visibility = BrickVisibility.new(self)
var controls = PropertyControls.new(self)  # the property-row controls (inputs, variable pickers, V/L rows)
var brick_types: Dictionary = BrickCatalog.get_brick_types_layout()

# Icon mapping for brick headers (EditorIcons)

# Track To axis strings shared with native track_to_executor.cpp / edit_object_executor.cpp.
# Older spellings: X/Y/Z mean +X/+Y/+Z; "Y (Up)" (an older default) always ran as -Z.
const TRACK_AXIS_ALIASES := {"X": "+X", "Y": "+Y", "Z": "+Z", "Y (Up)": "-Z"}

# Brick property definitions live in each brick's native schema (GDLinkBrickRegistry).

# Color scheme - Grey theme matching addon UI
const COLORS = BrickCatalog.COLORS

var brick_counter: int = 0

# DPI scaling: brick widths are normalised for the editor scale
var editor_scale: float = 1.0  # Set by LogicBricksEditor
const EditorPalette = preload("res://addons/gdlink/editor/editor_palette.gd")

# Selection color - customizable (default: bright cyan for high visibility)
var selection_color: Color = Color("#00D4FF")  # Bright cyan - can be customized
var _brick_config_cache: Dictionary = {}
var _property_config_cache: Dictionary = {}
var _menu_types_cache: Dictionary = {}
var _menu_categories_cache: Dictionary = {}
static var _native_metadata = null

static func _get_native_metadata():
	if _native_metadata != null:
		return _native_metadata
	if ClassDB.class_exists("GDLinkEditorMetadata"):
		_native_metadata = ClassDB.instantiate("GDLinkEditorMetadata")
	return _native_metadata


func clear_variable_picker_cache() -> void:
	controls.bindings.clear_cache()

func _clear_menu_cache() -> void:
	_menu_types_cache.clear()
	_menu_categories_cache.clear()

func _schema_cache_key(category: String, brick_type: String) -> String:
	return "%s|%s" % [category, brick_type]

func _registry_id(category: String, brick_type: String) -> String:
	if not ClassDB.class_exists("GDLinkBrickRegistry"):
		return ""
	return str(ClassDB.class_call_static("GDLinkBrickRegistry", "find_id_by_name", brick_type, category))

func _has_brick_config(category: String, brick_type: String) -> bool:
	return not _registry_id(category, brick_type).is_empty()

func _should_show_debug_toggle(_brick_type: String) -> bool:
	return true

func _get_brick_config(category: String, brick_type: String) -> Dictionary:
	var cache_key := _schema_cache_key(category, brick_type)
	if _brick_config_cache.has(cache_key):
		return _brick_config_cache[cache_key]
	var config: Dictionary = {"properties": {}}
	var id := _registry_id(category, brick_type)
	if not id.is_empty():
		config = {"properties": ClassDB.class_call_static("GDLinkBrickRegistry", "get_property_configs", id)}
	_brick_config_cache[cache_key] = config
	return config

func get_schema_cache_stats() -> Dictionary:
	return {
		"brick_config_cache_size": _brick_config_cache.size(),
		"property_config_cache_size": _property_config_cache.size(),
		"variable_name_cache_size": controls.bindings.cache_size(),
		"menu_types_cache_size": _menu_types_cache.size(),
		"menu_categories_cache_size": _menu_categories_cache.size()
	}

func get_brick_types(category: String) -> Array:
	_sync_menu_context_from_selected_object()
	var cache_key := "%s|%s|%s" % [category, selected_dimension, selected_host_context]
	if _menu_types_cache.has(cache_key):
		return _menu_types_cache[cache_key]
	var result := BrickCatalog.filter_menu_items(brick_types.get(category, []), selected_dimension, selected_host_context,
			category)
	_menu_types_cache[cache_key] = result
	return result

func get_brick_categories(category: String) -> Dictionary:
	_sync_menu_context_from_selected_object()
	var cache_key := "%s|%s|%s" % [category, selected_dimension, selected_host_context]
	if _menu_categories_cache.has(cache_key):
		return _menu_categories_cache[cache_key]
	var result := BrickCatalog.build_dimension_menu(BrickCatalog.get_brick_categories_layout().get(category, {}),
			selected_dimension, selected_host_context, category)
	_menu_categories_cache[cache_key] = result
	return result

func _sync_menu_context_from_selected_object() -> void:
	if selected_object == null or not is_instance_valid(selected_object):
		return
	var old_dimension := selected_dimension
	var old_host_context := selected_host_context
	selected_host_context = BrickCatalog.get_host_context_for_node(selected_object)
	if selected_host_context == BrickCatalog.HOST_NODE3D:
		selected_dimension = "3D"
	else:
		selected_dimension = "2D"
	if old_dimension != selected_dimension or old_host_context != selected_host_context:
		_clear_menu_cache()

func get_brick_property_configs(category: String, brick_type: String) -> Dictionary:
	var cache_key := _schema_cache_key(category, brick_type)
	if _property_config_cache.has(cache_key):
		return _property_config_cache[cache_key]
	var config: Dictionary = _get_brick_config(category, brick_type)
	var properties: Dictionary = config.get("properties", {})
	_property_config_cache[cache_key] = properties
	return properties

func validate_property_schema(category: String, brick_type: String) -> Array:
	var property_schema := get_brick_property_configs(category, brick_type)
	return _get_native_metadata().validate_property_schema(property_schema)

func audit_saved_property_keys(category: String, brick_type: String, saved_properties: Dictionary) -> Dictionary:
	var property_schema := get_brick_property_configs(category, brick_type)
	return _get_native_metadata().audit_saved_property_keys(saved_properties, property_schema)

func rename_variable_references_in_props(category: String, brick_type: String, props: Dictionary, scope: String,
		old_name: String, new_name: String) -> bool:
	var result: Dictionary = GDLinkEditorGraph.rename_variable_references(
		[{"category": category, "brick_type": brick_type, "properties": props}], scope, old_name, new_name)
	if int(result.count) == 0:
		return false
	var renamed: Dictionary = result.changed[0].properties
	for key in renamed:
		props[key] = renamed[key]
	return true

func create_brick(brick_data: Dictionary, parent: Node):
	return _builder.create_brick(brick_data, parent)

func _get_effective_brick_config(category: String, brick_type: String) -> Dictionary:
	# Listeners' "invert" is part of their schema now; nothing is added here.
	return _get_brick_config(category, brick_type)

func _prepare_brick_property_values(config: Dictionary, properties: Dictionary, brick_data: Dictionary,
		brick_type: String) -> void:
	for prop_name in config.get("properties", {}).keys():
		var prop_config: Dictionary = config["properties"][prop_name]
		var prop_value = properties.get(prop_name, prop_config.get("default", null))
		if prop_name == "gravity" and prop_value == 2400.0 and not brick_data.has("name"):
			prop_value = prop_config.get("default", prop_value)
		if brick_type in ["Motion", "Motion3D", "Motion2D"] and prop_name == "vector":
			prop_value = _normalize_motion_vector_value(properties, prop_config, prop_value)
		if not properties.has(prop_name) or properties[prop_name] != prop_value:
			properties[prop_name] = prop_value

func _normalize_motion_vector_value(properties: Dictionary, prop_config: Dictionary, prop_value):
	if properties.has("vector"):
		var vec = properties["vector"]
		if vec is Vector3:
			return vec
		if vec is Dictionary and vec.has("x"):
			return Vector3(vec["x"], vec["y"], vec["z"])
		return prop_config.get("default", prop_value)
	if properties.has("direction"):
		var dir = properties["direction"]
		if dir is Vector3:
			return dir
		if dir is Dictionary:
			return Vector3(dir["x"], dir["y"], dir["z"])
	if properties.has("axis"):
		var axis = properties["axis"]
		if axis is Vector3:
			return axis
		if axis is Dictionary:
			return Vector3(axis["x"], axis["y"], axis["z"])
	return prop_value

func _build_brick_property_controls(brick: BrickNode, content: VBoxContainer, config: Dictionary,
		properties: Dictionary, _brick_data: Dictionary, brick_type: String) -> void:
	if not is_instance_valid(brick) or not is_instance_valid(content):
		return
	if brick.controls_built:
		return
	var old_dimension := selected_dimension
	selected_dimension = str(brick.dimension)
	var bottom_padding := content.get_node_or_null("BottomPadding")
	if bottom_padding:
		content.remove_child(bottom_padding)
	var jump_properties = ["jump_force", "max_jumps", "fall_multiplier", "jump_cooldown"]
	var gravity_property = "gravity"
	var is_jump_enabled = properties.get("character_jump", false)
	content.add_theme_constant_override("separation", int(2 / editor_scale))
	var current_bool_row: HBoxContainer = null
	for prop_name in config.get("properties", {}).keys():
		var prop_config: Dictionary = config["properties"][prop_name]
		var prop_value = properties.get(prop_name, prop_config.get("default", null))
		var prop_control = controls._create_property_control(prop_name, prop_config, prop_value, brick_type, properties)
		if prop_control == null:
			continue
		if prop_config.has("visible_if"):
			var visible_conditions = prop_config["visible_if"]
			prop_control.visible = BrickCatalog.evaluate_visible_if(visible_conditions, properties)
			prop_control.set_meta("visible_if", visible_conditions)
		if bool(prop_config.get("hidden", false)):
			prop_control.visible = false
		if bool(prop_config.get("hide_in_2d", false)):
			prop_control.set_meta("hide_in_2d", true)
			if selected_dimension == "2D":
				prop_control.visible = false
		if bool(prop_config.get("force_new_row", false)):
			current_bool_row = null
		if prop_control is Button and prop_control.toggle_mode and not (prop_control is OptionButton):
			if current_bool_row and not current_bool_row.get_meta("is_checkbox_group", false):
				current_bool_row = null
			if current_bool_row == null:
				current_bool_row = HBoxContainer.new()
				current_bool_row.name = "BoolRow"
				current_bool_row.add_theme_constant_override("separation", int(10 / editor_scale))
				current_bool_row.set_meta("is_checkbox_group", true)
				content.add_child(current_bool_row)
			current_bool_row.add_child(prop_control)
		else:
			if current_bool_row and current_bool_row.get_meta("is_checkbox_group", false):
				current_bool_row = null
			if not prop_control.get_meta("is_vl_wrapper", false):
				prop_control.set_meta("property_name", prop_name)
			if (brick_type == "Motion2D" or brick_type == "Motion3D") and prop_name in jump_properties:
				prop_control.set_meta("is_jump_property", true)
				prop_control.visible = is_jump_enabled
			if (brick_type == "Motion2D" or brick_type == "Motion3D") and prop_name == gravity_property:
				prop_control.set_meta("is_gravity_property", true)
				prop_control.visible = not is_jump_enabled
			var pack_group = prop_config.get("pack_group", "")
			var pack_group_max_items := int(prop_config.get("pack_group_max_items", 3))
			var has_vl_bindings: bool = prop_config.get("type", "") in ["int", "float", "string",
					"color"] and not prop_config.get("no_vl", false)
			if current_bool_row:
				var row_pack_name = current_bool_row.get_meta("pack_group_name", "")
				var row_is_bool = current_bool_row.get_meta("is_checkbox_group", false)
				if row_is_bool:
					current_bool_row = null
				elif row_pack_name != pack_group:
					current_bool_row = null
				elif pack_group != "" and current_bool_row.get_meta("property_count", 0) >= pack_group_max_items:
					current_bool_row = null
				elif has_vl_bindings and current_bool_row.get_meta("vl_count", 0) >= 2:
					current_bool_row = null
			if pack_group != "":
				if current_bool_row and current_bool_row.get_meta("pack_group_name", "") == pack_group:
					var spacer = Control.new()
					spacer.custom_minimum_size.x = 10
					current_bool_row.add_child(spacer)
					current_bool_row.add_child(prop_control)
					current_bool_row.set_meta("property_count", current_bool_row.get_meta("property_count", 0) + 1)
					if has_vl_bindings:
						current_bool_row.set_meta("vl_count", current_bool_row.get_meta("vl_count", 0) + 1)
				else:
					current_bool_row = HBoxContainer.new()
					current_bool_row.name = "PackRow_" + pack_group
					current_bool_row.add_theme_constant_override("separation", int(2 / editor_scale))
					current_bool_row.set_meta("pack_group_name", pack_group)
					current_bool_row.set_meta("property_count", 1)
					current_bool_row.set_meta("vl_count", 1 if has_vl_bindings else 0)
					current_bool_row.alignment = BoxContainer.ALIGNMENT_BEGIN
					current_bool_row.add_child(prop_control)
					content.add_child(current_bool_row)
			else:
				content.add_child(prop_control)
	if bottom_padding:
		content.add_child(bottom_padding)
	selected_dimension = old_dimension
	brick.controls_built = true

func _ensure_brick_controls_ready(brick: BrickNode, content: VBoxContainer = null) -> void:
	if not is_instance_valid(brick):
		return
	if brick.controls_ready:
		return
	if not content:
		content = brick.get_node_or_null("ContentContainer")
	if not content:
		return

	var built_now := false
	if not brick.controls_built:
		var category := str(brick.category)
		var lazy_brick_type := str(brick.brick_type)
		var config: Dictionary = brick.lazy_property_config
		var lazy_props: Dictionary = brick.properties
		_build_brick_property_controls(brick, content, config, lazy_props, {}, lazy_brick_type)
		built_now = true

	# Build the per-brick control index before signal hookup so bulk graph load
	# avoids a second full recursive scan of the same freshly-created controls.
	_index_brick_controls(brick)
	_connect_property_controls(brick, content)

	var brick_type := str(brick.brick_type)
	var props: Dictionary = brick.properties
	if brick_type == "Motion2D":
		visibility.update_motion_vector_axes(content, str(props.get("motion_type", "move")), brick_type)
	_update_conditional_visibility(brick, content, props)
	brick.controls_ready = true
	if built_now:
		brick_controls_ready.emit(brick)

func _index_brick_controls(brick: BrickNode) -> void:
	if not is_instance_valid(brick):
		return
	var content = brick.get_node_or_null("ContentContainer")
	if not content:
		return

	var property_controls := {}
	var option_controls := {}
	var vl_controls := {}
	var debug_controls := {}
	var nodes_to_visit: Array = []
	nodes_to_visit.append_array(content.get_children())
	var safety := 0

	while nodes_to_visit.size() > 0 and safety < 1500:
		safety += 1
		var node: Node = nodes_to_visit.pop_front()
		if node.has_meta("property_name"):
			var prop_name := str(node.get_meta("property_name"))
			if not prop_name.is_empty():
				property_controls[prop_name] = node
				if node is OptionButton:
					option_controls[prop_name] = node
				else:
					for child in node.get_children():
						if child is OptionButton:
							option_controls[prop_name] = child
							break
		if node.get_meta("is_vl_wrapper", false):
			var wrapped_prop := _find_first_property_name(node)
			if not wrapped_prop.is_empty():
				vl_controls[wrapped_prop] = node
		if node.get_meta("is_vl_control", false):
			var vl_prop := _infer_vl_property_name(node)
			if not vl_prop.is_empty():
				vl_controls[vl_prop] = node
		if node.name == "DebugToggle":
			debug_controls["brick"] = node
		if node is Container or node is Control:
			nodes_to_visit.append_array(node.get_children())

	var titlebar = brick.get_titlebar_hbox()
	var debug_toggle = titlebar.find_child("DebugToggle", true, false) if titlebar else brick.find_child("DebugToggle",
			true, false)
	if debug_toggle and is_instance_valid(debug_toggle):
		debug_controls["brick"] = debug_toggle

	brick.set_meta("_property_control_index", property_controls)
	brick.set_meta("_option_control_index", option_controls)
	brick.set_meta("_vl_control_index", vl_controls)
	brick.set_meta("_debug_control_index", debug_controls)

func _find_first_property_name(root: Node) -> String:
	var nodes_to_visit: Array = []
	nodes_to_visit.append_array(root.get_children())
	var safety := 0
	while nodes_to_visit.size() > 0 and safety < 100:
		safety += 1
		var node: Node = nodes_to_visit.pop_front()
		if node.has_meta("property_name"):
			return str(node.get_meta("property_name"))
		nodes_to_visit.append_array(node.get_children())
	return ""

func _infer_vl_property_name(node: Node) -> String:
	var node_name := str(node.name)
	for suffix in ["_VarInput", "_LBtn", "_GBtn", "_DbgBtn", "_VBtn"]:
		if node_name.ends_with(suffix):
			return node_name.trim_suffix(suffix)
	return ""

func serialize_brick(brick: BrickNode) -> Dictionary:
	var properties = {}
	var brick_name = ""
	# Read the enabled state from metadata (kept current by the title bar checkbox's signal).
	var enabled = brick.enabled

	# Get brick name from metadata (more reliable than crawling UI)
	brick_name = brick.brick_name

	# Get properties from UI controls
	# Properties live inside the ContentContainer child.
	var content = brick.get_node_or_null("ContentContainer")
	if content:
		# Breadth-first search, so packed rows (HBoxContainers) are included
		var nodes_to_visit = content.get_children()

		# Iteration cap as a safety net (a tree cannot loop)
		var safety_counter = 0
		var max_iterations = 1000

		while nodes_to_visit.size() > 0:
			safety_counter += 1
			if safety_counter > max_iterations:
				push_error("GDLink: Max recursion depth reached in serialize_brick")
				break

			var child = nodes_to_visit.pop_front()

			# Case 1: Generic Container / Layout Group / Packed Row
			# If it's a container but doesn't have a property name, it's structure. Recurse.
			if child is Container and not child.has_meta("property_name"):
				nodes_to_visit.append_array(child.get_children())
				continue

			# Case 2: Property Control (Container or Direct)
			if child.has_meta("property_name"):
				var prop_name = child.get_meta("property_name")

				# Sub-function to extract from a specific control node
				var extract_value = func(control):
					if control.name == "StateMaskContainer":
						properties[prop_name] = controls._read_state_mask_control(control)
						return true
					elif control is OptionButton:
						var selected_idx = control.selected
						if selected_idx >= 0:
							if control.get_meta("is_variable_picker", false) or control.get_meta("is_signal_dropdown", false):
								var selected_meta = control.get_item_metadata(selected_idx)
								if control.get_meta("is_signal_dropdown", false) and str(selected_meta).strip_edges() == "":
									var stored_props = brick.properties
									if stored_props is Dictionary and str(stored_props.get(prop_name, "")).strip_edges() != "":
										properties[prop_name] = stored_props[prop_name]
									else:
										properties[prop_name] = selected_meta
								else:
									properties[prop_name] = selected_meta
							else:
								if control.get_meta("uses_option_metadata", false):
									properties[prop_name] = control.get_item_metadata(selected_idx)
								else:
									properties[prop_name] = control.get_item_text(selected_idx)
						else:
							properties[prop_name] = ""
						return true
					elif control is ColorPickerButton:
						# MUST check before generic Button - ColorPickerButton inherits
						# Button with toggle_mode=true (same pattern as OptionButton)
						properties[prop_name] = control.color
						return true
					elif control is Button and control.toggle_mode:
						properties[prop_name] = control.button_pressed
						return true
					elif control is LineEdit:
						properties[prop_name] = control.text
						return true
					elif control is TextEdit:
						properties[prop_name] = control.text
						return true
					elif control is SpinBox or control is EditorSpinSlider:
						if control.has_method("apply"):
							control.apply() # Force Godot SpinBox to commit typed text
						properties[prop_name] = control.value
						return true
					elif control.name == "Vector3Inputs":
						var spin_x = control.find_child("SpinX", true, false)
						var spin_y = control.find_child("SpinY", true, false)
						var spin_z = control.find_child("SpinZ", true, false)
						if spin_x and spin_y:
							if spin_x.has_method("apply"): spin_x.apply()
							if spin_y.has_method("apply"): spin_y.apply()
							if spin_z and spin_z.has_method("apply"): spin_z.apply()
							var z_value = spin_z.value if spin_z else 0.0
							properties[prop_name] = Vector3(spin_x.value, spin_y.value, z_value)
						return true
					elif control.name == "Vector2Inputs":
						var spin_x = control.find_child("SpinX", true, false)
						var spin_y = control.find_child("SpinY", true, false)
						if spin_x and spin_y:
							if spin_x.has_method("apply"): spin_x.apply()
							if spin_y.has_method("apply"): spin_y.apply()
							properties[prop_name] = Vector2(spin_x.value, spin_y.value)
						return true
					elif control.name == "KeyCaptureContainer":
						var key_input = control.get_node_or_null("KeyInput")
						if key_input:
							properties[prop_name] = key_input.text
						return true
					return false

				# If child IS the control (e.g. Bool toggle button created directly)
				if extract_value.call(child):
					pass
				else:
					# If child is the Container (Standard Property), check its children
					for sub_control in child.get_children():
						if sub_control is Label: continue
						if sub_control.get_meta("is_vl_control", false): continue
						if extract_value.call(sub_control):
							break

	# Also preserve stored properties that don't have UI controls
	for key in brick.properties:
		if not properties.has(key):
			properties[key] = brick.properties[key]

	properties["verbose"] = bool(brick.debug_verbose)

	var is_expanded = brick.expanded
	var user_hidden = brick.user_hidden
	var saved_category = brick.category
	var saved_brick_type = brick.brick_type

	# Ensure gate bricks always persist their effective gate_type.
	if saved_category == "Gate":
		var gate_serialized = ""
		if properties.has("gate_type"):
			gate_serialized = str(properties["gate_type"]).strip_edges()
		else:
			gate_serialized = str(brick.properties.get("gate_type", "")).strip_edges()
		if gate_serialized != "" and gate_serialized != saved_brick_type:
			saved_brick_type = gate_serialized
			brick.brick_type = gate_serialized

	return {
		"name": brick.name,  # Save brick ID for connection restoration
		"brick_name": brick_name,  # User-friendly name
		"enabled": enabled,  # Runtime enable/disable
		"category": saved_category,
		"brick_type": saved_brick_type,  # brick_type is stable; type changes with gate_type
		"position": brick.position_offset,
		"size": brick.size, # Save size (Vector2) for accurate restoration
		"properties": properties,
		"debug_verbose": properties.get("verbose", false),
		"expanded": is_expanded,
		"user_hidden": user_hidden, # Save hidden state for persistence
		"brick_color": brick.brick_color.to_html() if brick.brick_color is Color else null, # Save custom color as hex string
		"dimension": brick.dimension,  # Save 2D/3D context
		"global": brick.global_group.duplicate(true),  # Global brick group ({} when not Global)
	}

func _connect_property_controls(brick: BrickNode, content: VBoxContainer):
	# Helper function to connect a single control
	var connect_control = func(control: Control, prop_name: String):
		if control.name == "StateMaskContainer":
			var nodes_to_visit: Array = [control]
			while not nodes_to_visit.is_empty():
				var node: Node = nodes_to_visit.pop_front()
				if node is Button and node.has_meta("state_bit"):
					if not node.toggled.is_connected(controls._on_state_mask_button_toggled):
						node.toggled.connect(controls._on_state_mask_button_toggled.bind(control, brick, prop_name))
				nodes_to_visit.append_array(node.get_children())
		elif control is OptionButton:
			if not control.item_selected.is_connected(self._on_property_changed):
				# Pass text string (not integer index) so visible_if comparisons work correctly
				control.item_selected.connect(func(index: int): _on_property_changed(control.get_item_text(index), brick,
						prop_name))
		elif control is ColorPickerButton:
			# MUST check before generic Button - ColorPickerButton inherits
			# Button with toggle_mode=true (same pattern as OptionButton)
			if not control.color_changed.is_connected(self._on_property_changed):
				control.color_changed.connect(_on_property_changed.bind(brick, prop_name))
			# Also flush on picker close (popup_hide). color_changed fires during drag
			# but the final committed value must be saved when the popup is dismissed (click away/ESC).
			if not control.get_popup().popup_hide.is_connected(self._on_color_picker_closed.bind(control, brick, prop_name)):
				control.get_popup().popup_hide.connect(_on_color_picker_closed.bind(control, brick, prop_name))
		elif control is Button and control.toggle_mode:
			if not control.toggled.is_connected(self._on_property_changed):
				control.toggled.connect(_on_property_changed.bind(brick, prop_name))
		elif control is LineEdit:
			if not control.text_changed.is_connected(self._on_property_changed):
				control.text_changed.connect(_on_property_changed.bind(brick, prop_name))
		elif control is TextEdit:
			if not control.text_changed.is_connected(self._on_property_changed):
				control.text_changed.connect(_on_property_changed.bind(brick, prop_name))
		elif control is SpinBox or control is EditorSpinSlider:
			if not control.value_changed.is_connected(self._on_property_changed):
				control.value_changed.connect(_on_property_changed.bind(brick, prop_name))
		elif control.name == "Vector3Inputs":
			var spin_x = control.find_child("SpinX", true, false)
			var spin_y = control.find_child("SpinY", true, false)
			var spin_z = control.find_child("SpinZ", true, false)
			if spin_x and not spin_x.value_changed.is_connected(self._on_property_changed):
				spin_x.value_changed.connect(_on_property_changed.bind(brick, prop_name))
			if spin_y and not spin_y.value_changed.is_connected(self._on_property_changed):
				spin_y.value_changed.connect(_on_property_changed.bind(brick, prop_name))
			if spin_z and not spin_z.value_changed.is_connected(self._on_property_changed):
				spin_z.value_changed.connect(_on_property_changed.bind(brick, prop_name))
		elif control.name == "Vector2Inputs":
			var spin_x = control.find_child("SpinX", true, false)
			var spin_y = control.find_child("SpinY", true, false)
			if spin_x and not spin_x.value_changed.is_connected(self._on_property_changed):
				spin_x.value_changed.connect(_on_property_changed.bind(brick, prop_name))
			if spin_y and not spin_y.value_changed.is_connected(self._on_property_changed):
				spin_y.value_changed.connect(_on_property_changed.bind(brick, prop_name))
		elif control.name == "KeyCaptureContainer":
			var key_input = control.get_node_or_null("KeyInput")
			if key_input and not key_input.text_changed.is_connected(self._on_property_changed):
				key_input.text_changed.connect(_on_property_changed.bind(brick, prop_name))

	if brick.has_meta("_property_control_index"):
		var property_index: Dictionary = brick.get_meta("_property_control_index", {})
		for prop_name in property_index.keys():
			var indexed = property_index[prop_name]
			if not indexed or not is_instance_valid(indexed):
				continue
			connect_control.call(indexed, str(prop_name))
			for sub_control in indexed.get_children():
				if sub_control is Label:
					continue
				if sub_control.get_meta("is_vl_control", false):
					continue
				connect_control.call(sub_control, str(prop_name))
		return

	# Same breadth-first walk as serialize_brick
	var nodes_to_visit = content.get_children()
	var safety_counter = 0

	while nodes_to_visit.size() > 0:
		safety_counter += 1
		if safety_counter > 1000: break

		var child = nodes_to_visit.pop_front()

		# Case 1: Generic Container (Recurse)
		if child is Container and not child.has_meta("property_name"):
			nodes_to_visit.append_array(child.get_children())
			continue

		# Case 2: Property Control
		if child.has_meta("property_name"):
			var prop_name = child.get_meta("property_name")

			# Try connecting child directly (e.g. toggle button)
			connect_control.call(child, prop_name)

			# Try connecting children (e.g. HBox -> SpinBox)
			for sub_control in child.get_children():
				if sub_control is Label: continue
				if sub_control.get_meta("is_vl_control", false): continue
				connect_control.call(sub_control, prop_name)


## Handle property changes from UI controls
func _on_property_changed(value, brick: BrickNode, prop_name: String):
	var props = brick.properties
	var content = brick.get_node_or_null("ContentContainer")
	if content:
		var option_btn = visibility.find_option_button_for_property(content, prop_name)
		if option_btn and option_btn.get_meta("uses_option_metadata", false):
			var selected_idx = option_btn.selected
			value = option_btn.get_item_metadata(selected_idx) if selected_idx >= 0 else ""
		elif option_btn and (option_btn.get_meta("is_variable_picker", false) or option_btn.get_meta("is_signal_dropdown",
				false)):
			var selected_idx = option_btn.selected
			value = option_btn.get_item_metadata(selected_idx) if selected_idx >= 0 else ""
			if option_btn.get_meta("is_signal_dropdown", false) and str(value).strip_edges() == "" and str(props.get(prop_name,
					"")).strip_edges() != "":
				value = props[prop_name]
	props[prop_name] = value
	brick.properties = props
	property_changed.emit(brick)

	var brick_type = brick.brick_type

	# Special handling: If jump checkbox changed, update visibility of jump properties
	if prop_name == "character_jump" and (brick_type == "Motion2D" or brick_type == "Motion3D"):
		if content:
			visibility.update_jump_properties_visibility(brick, content, value)

	# Update conditional visibility for any properties that depend on this property
	if content:
		_update_conditional_visibility(brick, content, props)
		controls._refresh_variable_picker_controls(content, props)

	# Special handling for Gate Type change (AND/OR/NAND/etc)
	if prop_name == "gate_type":
		# value is an integer index from item_selected signal - resolve to text
		var gate_text = value
		if value is int or value is float:
			# Find the OptionButton to get the actual text
			var option_btn = visibility.find_option_button_for_property(content, "gate_type")
			if option_btn and int(value) >= 0 and int(value) < option_btn.item_count:
				gate_text = option_btn.get_item_text(int(value))
			# Also fix the stored property to be text, not index
			props[prop_name] = gate_text
			brick.properties = props
		brick.brick_type = gate_text
		# Update title, preserving user label if present
		var user_label = ""
		if content:
			for child in content.get_children():
				var name_edit = child.get_node_or_null("BrickNameEdit")
				if name_edit:
					user_label = name_edit.text
					break

		if user_label.strip_edges() != "":
			brick.title = str(gate_text) + " - " + user_label
		else:
			brick.title = str(gate_text)

## Flush final color to metadata when the picker popup is dismissed.
## ColorPickerButton.color_changed fires live during drag but may not fire on final close.
func _on_color_picker_closed(control: ColorPickerButton, brick: BrickNode, prop_name: String):
	if not is_instance_valid(brick): return
	var props = brick.properties
	props[prop_name] = control.color
	brick.properties = props
	property_changed.emit(brick)

func _apply_brick_style(brick: BrickNode, category: String):
	_builder.apply_brick_style(brick, category)

func _toggle_brick_minimize(brick: BrickNode, btn: Button, content: VBoxContainer):
	var expanded = brick.expanded
	_apply_brick_expanded_state(brick, btn, content, not expanded)

func _apply_brick_expanded_state(brick: BrickNode, btn: Button, content: VBoxContainer, expanded: bool) -> void:
	brick.expanded = expanded

	var category = brick.category
	var category_width = EditorPalette.width_for(category, editor_scale)

	if not expanded:
		# Collapse: Hide properties, show only title
		btn.text = "+"  # Plus when collapsed
		btn.tooltip_text = "Expand"
		content.visible = false

		# HIDE Header Content (Name Field) when collapsed
		var header_container = brick.get_node_or_null("HeaderContainer")
		if header_container:
			var header_content = header_container.get_node_or_null("HeaderContent")
			if header_content:
				header_content.visible = false

		# Fallback: Iterate children
		if not header_container:
			for child in brick.get_children():
				if child.name == "HeaderContainer":
					var hc = child.get_node_or_null("HeaderContent")
					if hc: hc.visible = false
					break

		# Minimum size keeps the width when the brick is collapsed.
		brick.custom_minimum_size = Vector2(category_width,
				48 / editor_scale)  # Fixed collapsed height, full width (increased for alignment)
		# Explicitly set size to prevent shrinking
		brick.size = Vector2(category_width, 48 / editor_scale)
	else:
		# Expand: Show properties
		_ensure_brick_controls_ready(brick, content)
		btn.text = "-"  # Minus when expanded
		btn.tooltip_text = "Minimize"
		content.visible = true

		# SHOW Header Content (Name Field) if present
		var header_container = brick.get_node_or_null("HeaderContainer")
		if header_container:
			var header_content = header_container.get_node_or_null("HeaderContent")
			if header_content:
				header_content.visible = true

		# Fallback: Iterate children
		if not header_container:
			for child in brick.get_children():
				if child.name == "HeaderContainer":
					var hc = child.get_node_or_null("HeaderContent")
					if hc: hc.visible = true
					break

		# Set minimum width, let height auto-size
		brick.custom_minimum_size = Vector2(category_width, 0)  # Auto height, full width
		# Ensure width is maintained
		brick.size.x = category_width

	# Store the required width in metadata for enforcement
	brick.required_width = category_width

	# DON'T call reset_size() - it allows GraphNode to auto-size and shrink; the width is forced here and the
	# editor's layout pass (run when brick_resized is handled) works out the height.
	brick.size.x = category_width
	brick.custom_minimum_size.x = category_width

	brick_resized.emit(brick)  # Notify that brick size changed

## Enforce brick width based on category (called from LogicBricksEditor)
func enforce_brick_width(brick: BrickNode):
	if not is_instance_valid(brick):
		return

	var category = brick.category
	var category_width = EditorPalette.width_for(category, editor_scale)

	# Store width in metadata first
	brick.required_width = category_width

	# Ensure clip_contents is enabled
	brick.clip_contents = true

	# Force the width - set both minimum and current size
	brick.custom_minimum_size.x = category_width
	brick.size.x = category_width

	# Also clamp if somehow larger (belt and suspenders)
	if brick.size.x > category_width:
		brick.size.x = category_width

	# Connect resized signal to enforce width constraint (if not already connected)
	if not brick.resized.is_connected(_on_brick_resized):
		brick.resized.connect(_on_brick_resized.bind(brick))

## Callback to enforce maximum width when brick tries to auto-resize
func _on_brick_resized(brick: BrickNode):
	if not is_instance_valid(brick):
		return
	var required_width = brick.required_width
	if brick.size.x > required_width:
		brick.size.x = required_width


func _update_conditional_visibility(brick: BrickNode, content: VBoxContainer, current_properties: Dictionary):
	visibility.update_conditional_visibility(brick, content, current_properties)

# ---- Property control refresh ----------------------------------
# Widgets read a brick's properties metadata and update themselves; the editor stays the only writer of the records
# (property edits, undo, save). Called by the editor after undo / redo, loads and variable changes.

## Update brick UI controls to match property metadata
func update_brick_controls(brick: BrickNode) -> void:
	var props = brick.properties
	var content = brick.get_node_or_null("ContentContainer")
	if not content:
		return

	# Recursive search for controls with property_name metadata
	var nodes_to_visit: Array = []
	nodes_to_visit.append_array(content.get_children())
	var safety = 0

	while nodes_to_visit.size() > 0:
		safety += 1
		if safety > 1000:
			break

		var node: Node = nodes_to_visit.pop_front()

		# Skip V/L binding controls — they're updated separately below
		if node.get_meta("is_vl_control", false):
			continue

		if node.has_meta("property_name"):
			var prop_name: String = node.get_meta("property_name")
			if props.has(prop_name):
				controls.update_single_property_control(node, props[prop_name])
			# Don't recurse into property containers — handled by update_single_property_control
			continue

		# Recurse into containers (BoolRow, PackRow, etc.)
		if node is Container:
			nodes_to_visit.append_array(node.get_children())

	# Refresh V/L binding UI state from properties
	controls.refresh_vl_binding_state(content, props)
	controls._refresh_variable_picker_controls(content, props)

	var debug_toggle = brick.find_child("DebugToggle", true, false)
	if debug_toggle and debug_toggle is Button:
		debug_toggle.button_pressed = bool(brick.debug_verbose)

## Helper function to update brick visibility (called deferred)
func update_brick_visibility(brick: BrickNode, content: VBoxContainer, jump_enabled: bool):
	if is_instance_valid(brick) and is_instance_valid(content):
		visibility.update_jump_properties_visibility(brick, content, jump_enabled)

func refresh_variable_pickers(graph_edit: GraphEdit) -> void:
	if not graph_edit or not is_instance_valid(graph_edit):
		return

	for child in graph_edit.get_children():
		if child is GraphNode:
			var content = child.get_node_or_null("ContentContainer")
			if not content:
				continue
			var props: Dictionary = child.properties
			controls._refresh_variable_picker_controls(content, props)


## The Global button's look: teal when the brick is a Global copy, grey otherwise.
func update_global_button(brick: BrickNode, button: Button = null) -> void:
	if button == null:
		button = brick.find_child("GlobalButton", true, false)
	if button == null:
		return
	var on := not brick.global_group.is_empty()
	var style := StyleBoxFlat.new()
	style.set_corner_radius_all(3)
	style.content_margin_left = 5
	style.content_margin_right = 5
	style.content_margin_top = 1
	style.content_margin_bottom = 1
	if on:
		style.bg_color = Color(0.06, 0.43, 0.34)
		style.border_color = Color(0.36, 0.79, 0.65)
		style.set_border_width_all(1)
	else:
		style.bg_color = Color(0.2, 0.2, 0.2, 0.3)
	for state_name in ["normal", "hover", "pressed", "focus"]:
		button.add_theme_stylebox_override(state_name, style)
	button.add_theme_color_override("font_color", Color(0.88, 1.0, 0.95) if on else Color(0.6, 0.6, 0.6))
	button.tooltip_text = (("Global: linked copies of this brick run in other States and share its settings.\nClick to "
			+ "choose the States.") if on
		else "Make Global: put linked copies of this brick's chain in other States.")
