@tool
extends RefCounted

const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")

var _factory_ref: WeakRef
var _factory:
	get:
		return _factory_ref.get_ref()

func _init(factory) -> void:
	_factory_ref = weakref(factory)

## Update visibility of jump-related properties when jump checkbox changes
func update_jump_properties_visibility(brick: BrickNode, content: VBoxContainer, jump_enabled: bool):
	# Ensure we have the content container (in case it wasn't passed correctly)
	if not content:
		content = brick.get_node_or_null("ContentContainer")
		if not content:
			return

	# Recursive search: jump properties may be inside pack row HBoxContainers
	var nodes_to_check: Array = []
	nodes_to_check.append_array(content.get_children())
	var safety := 0
	while nodes_to_check.size() > 0 and safety < 500:
		safety += 1
		var node = nodes_to_check.pop_front()

		if node.has_meta("is_jump_property"):
			node.visible = jump_enabled
		elif node.has_meta("is_gravity_property"):
			node.visible = not jump_enabled
		elif node is Container and not node.has_meta("property_name"):
			# Recurse into pack rows and other layout containers
			nodes_to_check.append_array(node.get_children())

	# Trigger brick resize to accommodate new visible properties
	if is_instance_valid(brick):
		brick.reset_size()  # Force GraphNode to recalculate size
		_factory.enforce_brick_width(brick)  # Re-clamp width after reset_size
		_factory.brick_resized.emit(brick)  # Notify that brick size changed

static func _check_visible_if(conditions: Dictionary, current_props: Dictionary) -> bool:
	return BrickCatalog.evaluate_visible_if(conditions, current_props)


## Update visibility of properties based on visible_if conditions
func update_conditional_visibility(brick: BrickNode, content: VBoxContainer, current_properties: Dictionary):
	if not content:
		content = brick.get_node_or_null("ContentContainer")
		if not content:
			return

	# Recursive search for controls with visible_if metadata
	var nodes_to_check: Array = []
	nodes_to_check.append_array(content.get_children())
	var safety := 0
	var visibility_changed := false

	while nodes_to_check.size() > 0 and safety < 500:
		safety += 1
		var node = nodes_to_check.pop_front()

		if node.has_meta("visible_if"):
			var visible_conditions = node.get_meta("visible_if")
			var should_be_visible = _check_visible_if(visible_conditions, current_properties)
			if bool(node.get_meta("hide_in_2d", false)) and _factory.selected_dimension == "2D":
				should_be_visible = false

			# Update visibility if changed
			if node.visible != should_be_visible:
				node.visible = should_be_visible
				visibility_changed = true

		# Recurse into containers
		if node is Container and not node.has_meta("property_name"):
			nodes_to_check.append_array(node.get_children())

	# Hide pack_group rows whose every property child is invisible (prevents empty rows
	# from contributing layout height when all their contents are conditionally hidden).
	# A "property child" is either a node with property_name meta OR a VLWrapper
	# (VBoxContainer tagged is_vl_wrapper - the wrapper has no property_name but its
	# inner container does; visibility is tracked on the wrapper itself).
	for row in content.get_children():
		if not (row is HBoxContainer and row.has_meta("pack_group_name")):
			continue
		var any_prop_visible := false
		for item in row.get_children():
			var is_prop: bool = item.has_meta("property_name") or item.get_meta("is_vl_wrapper", false)
			if is_prop and item.visible:
				any_prop_visible = true
				break
		if row.visible != any_prop_visible:
			row.visible = any_prop_visible
			visibility_changed = true

	# Trigger brick resize if visibility changed
	if visibility_changed and is_instance_valid(brick):
		brick.reset_size()
		_factory.enforce_brick_width(brick)
		_factory.brick_resized.emit(brick)

## Find an OptionButton control for a given property name (recursive search)
func find_option_button_for_property(content: VBoxContainer, prop_name: String) -> OptionButton:
	if not content:
		return null
	var brick = content.get_parent()
	if brick and brick.has_meta("_option_control_index"):
		var option_index: Dictionary = brick.get_meta("_option_control_index", {})
		var indexed = option_index.get(prop_name, null)
		if indexed and is_instance_valid(indexed) and indexed is OptionButton:
			return indexed
	var nodes_to_check: Array = []
	nodes_to_check.append_array(content.get_children())
	var safety := 0
	while nodes_to_check.size() > 0 and safety < 500:
		safety += 1
		var node = nodes_to_check.pop_front()
		if node.has_meta("property_name") and node.get_meta("property_name") == prop_name:
			# Check if node itself is an OptionButton
			if node is OptionButton:
				return node
			# Check children
			for child in node.get_children():
				if child is OptionButton:
					return child
		elif node is Container and not node.has_meta("property_name"):
			nodes_to_check.append_array(node.get_children())
	return null

func _find_property_control(content: Control, prop_name: String) -> Control:
	if not content:
		return null
	var brick = content.get_parent()
	if brick and brick.has_meta("_property_control_index"):
		var property_index: Dictionary = brick.get_meta("_property_control_index", {})
		var indexed = property_index.get(prop_name, null)
		if indexed and is_instance_valid(indexed) and indexed is Control:
			return indexed
	var nodes_to_check: Array = []
	nodes_to_check.append_array(content.get_children())
	var safety := 0
	while nodes_to_check.size() > 0 and safety < 500:
		safety += 1
		var node = nodes_to_check.pop_front()
		if node.has_meta("property_name") and node.get_meta("property_name") == prop_name:
			return node
		if node is Container:
			nodes_to_check.append_array(node.get_children())
	return null

func update_motion_vector_axes(content: VBoxContainer, motion_type: String, brick_type: String = "Motion2D"):
	var vector_container = _find_property_control(content, "vector")
	if not vector_container:
		return
	var inputs_container = vector_container.get_node_or_null("Vector3Inputs")
	if not inputs_container:
		return

	var brick = content.get_parent()
	var props: Dictionary = brick.properties
	var actual_type = str(brick.brick_type)
	var is_motion2d = (actual_type == "Motion2D")
	var is_motion3d = (actual_type == "Motion3D" or (actual_type == "Motion" and brick.dimension == "3D"))

	apply_motion_vector_axis_visibility(inputs_container, is_motion2d, is_motion3d, motion_type)
	_update_motion_vector_tooltip(vector_container, is_motion2d, motion_type)

	var spin_x = inputs_container.find_child("SpinX", true, false)
	var spin_y = inputs_container.find_child("SpinY", true, false)
	var spin_z = inputs_container.find_child("SpinZ", true, false)

	if is_motion2d and motion_type == "rotate" and spin_z and abs(spin_z.value) < 0.0001:
		spin_z.value = 1.0

	if is_motion2d or is_motion3d:
		var new_vector = Vector3(
			spin_x.value if spin_x else 0.0,
			spin_y.value if spin_y else 0.0,
			spin_z.value if spin_z else 0.0
		)
		props["vector"] = new_vector
		brick.properties = props
		_factory.property_changed.emit(brick)

	if is_instance_valid(brick):
		brick.reset_size()
		_factory.enforce_brick_width(brick)  # Re-clamp width after reset_size
		_factory.brick_resized.emit(brick)

func apply_motion_vector_axis_visibility(inputs_container: Control, is_motion2d: bool, is_motion3d: bool,
		motion_type: String):
	var show_x := true
	var show_y := true
	var show_z := true

	if is_motion2d:
		if motion_type == "rotate":
			show_x = false
			show_y = false
			show_z = true
		else:
			show_x = true
			show_y = true
			show_z = false
	elif not is_motion3d:
		show_x = true
		show_y = true
		show_z = true

	set_axis_visibility(inputs_container, "AxisRowX", show_x)
	set_axis_visibility(inputs_container, "AxisRowY", show_y)
	set_axis_visibility(inputs_container, "AxisRowZ", show_z)
	inputs_container.queue_sort()

func set_axis_visibility(inputs_container: Control, row_name: String, is_visible: bool) -> void:
	var row = inputs_container.get_node_or_null(row_name)
	if row:
		row.visible = is_visible

func _update_motion_vector_tooltip(vector_container: Control, is_motion2d: bool, motion_type: String) -> void:
	if is_motion2d:
		if motion_type == "rotate":
			vector_container.tooltip_text = "Z sets the 2D rotation speed in degrees per second."
		elif motion_type == "Top-Down":
			vector_container.tooltip_text = "Top-Down uses X and Y. Character mode enables floating collision-aware movement."
		else:
			vector_container.tooltip_text = "2D move uses X and Y. Rotate is the Z-only mode."
