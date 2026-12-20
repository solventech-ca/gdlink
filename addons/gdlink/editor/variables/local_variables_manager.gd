extends RefCounted

# Constraints are stored separately so the value dict stays flat.
# Format: node meta "local_var_constraints" -> { "var_name": { "min": x, "max": y } }
const VariableTypes = preload("res://addons/gdlink/editor/variables/variable_types.gd")
const TIMER_TYPE := VariableTypes.TIMER
const TIMER_DEFAULT_DURATION := VariableTypes.TIMER_DEFAULT_DURATION

static func make_timer_value(timer_mode: String = "Count Up", duration_seconds: float = TIMER_DEFAULT_DURATION,
		format: String = "MM:SS") -> Dictionary:
	return VariableTypes.make_timer(timer_mode, duration_seconds, format)

static func normalize_timer_value(value: Variant, timer_mode: String = "Count Up",
		duration_seconds: float = TIMER_DEFAULT_DURATION) -> Dictionary:
	return VariableTypes.normalize_timer(value, timer_mode, duration_seconds)

func _ensure_type_meta(node: Node) -> Dictionary:
	var type_map: Dictionary = node.get_meta("local_var_types", {})
	if not node.has_meta("local_var_types"):
		node.set_meta("local_var_types", type_map)
	return type_map

func set_variable_type(node: Node, var_name: String, var_type: String) -> void:
	if not node:
		return
	var type_map := _ensure_type_meta(node)
	if var_type.strip_edges().is_empty():
		type_map.erase(var_name)
	else:
		type_map[var_name] = var_type
	node.set_meta("local_var_types", type_map)

func get_variable_type(node: Node, var_name: String) -> String:
	if not node:
		return ""
	var type_map: Dictionary = node.get_meta("local_var_types", {})
	return str(type_map.get(var_name, ""))

func _clamp_with_constraints(value: Variant, constraints: Dictionary) -> Variant:
	if not (value is float or value is int):
		return value
	var result: float = float(value)
	if constraints.has("min"):
		result = max(result, float(constraints["min"]))
	if constraints.has("max"):
		result = min(result, float(constraints["max"]))
	return int(result) if value is int else result

func set_variable(node: Node, var_name: String, value: Variant) -> void:
	if not node.has_meta("local_variables"):
		node.set_meta("local_variables", {})

	var declared_type := get_variable_type(node, var_name)
	if declared_type == TIMER_TYPE:
		value = normalize_timer_value(value)

	# Enforce min/max at the variable level on every write.
	var constraints: Dictionary = node.get_meta("local_var_constraints", {})
	if constraints.has(var_name):
		var c: Dictionary = constraints[var_name]
		value = _clamp_with_constraints(value, c)

	var local_vars = node.get_meta("local_variables")
	local_vars[var_name] = value
	node.set_meta("local_variables", local_vars)

## Set min/max constraints for a local variable.
func set_constraints(node: Node, var_name: String, min_val: Variant, max_val: Variant) -> void:
	if not node.has_meta("local_var_constraints"):
		node.set_meta("local_var_constraints", {})
	var constraints = node.get_meta("local_var_constraints")
	var entry := {}
	if min_val != null:
		entry["min"] = min_val
	if max_val != null:
		entry["max"] = max_val
	if entry.is_empty():
		constraints.erase(var_name)
	else:
		constraints[var_name] = entry
	node.set_meta("local_var_constraints", constraints)

## Return min/max dict for var_name, or empty dict if none defined.
func get_constraints(node: Node, var_name: String) -> Dictionary:
	var constraints: Dictionary = node.get_meta("local_var_constraints", {})
	return constraints.get(var_name, {})

func clear_constraints(node: Node, var_name: String) -> void:
	if not node.has_meta("local_var_constraints"):
		return
	var constraints = node.get_meta("local_var_constraints")
	if constraints.has(var_name):
		constraints.erase(var_name)
		node.set_meta("local_var_constraints", constraints)

func get_variable(node: Node, var_name: String, default = null) -> Variant:
	if not node.has_meta("local_variables"):
		return default
	var local_vars = node.get_meta("local_variables")
	return local_vars.get(var_name, default)

func has_variable(node: Node, var_name: String) -> bool:
	if not node.has_meta("local_variables"):
		return false
	var local_vars = node.get_meta("local_variables")
	return local_vars.has(var_name)

func get_all_variables(node: Node) -> Dictionary:
	if not node.has_meta("local_variables"):
		return {}
	return node.get_meta("local_variables").duplicate()

func delete_variable(node: Node, var_name: String) -> void:
	if not node.has_meta("local_variables"):
		return
	var local_vars = node.get_meta("local_variables")
	local_vars.erase(var_name)
	node.set_meta("local_variables", local_vars)
	if node.has_meta("local_var_types"):
		var type_map = node.get_meta("local_var_types")
		type_map.erase(var_name)
		node.set_meta("local_var_types", type_map)
	# Also remove constraints
	if node.has_meta("local_var_constraints"):
		var constraints = node.get_meta("local_var_constraints")
		constraints.erase(var_name)
		node.set_meta("local_var_constraints", constraints)
	if node.has_meta("local_var_debug"):
		var debug_map = node.get_meta("local_var_debug")
		debug_map.erase(var_name)
		node.set_meta("local_var_debug", debug_map)

func rename_variable(node: Node, old_name: String, new_name: String) -> bool:
	if old_name == new_name or old_name.strip_edges() == "" or new_name.strip_edges() == "":
		return false
	if not node.has_meta("local_variables"):
		return false

	var local_vars: Dictionary = node.get_meta("local_variables")
	if not local_vars.has(old_name):
		return false

	var value: Variant = local_vars[old_name]
	local_vars.erase(old_name)
	local_vars[new_name] = value
	node.set_meta("local_variables", local_vars)

	if node.has_meta("local_var_types"):
		var type_map: Dictionary = node.get_meta("local_var_types")
		if type_map.has(old_name):
			var type_value: Variant = type_map[old_name]
			type_map.erase(old_name)
			type_map[new_name] = type_value
			node.set_meta("local_var_types", type_map)

	if node.has_meta("local_var_constraints"):
		var constraints: Dictionary = node.get_meta("local_var_constraints")
		if constraints.has(old_name):
			var entry: Variant = constraints[old_name]
			constraints.erase(old_name)
			constraints[new_name] = entry
			node.set_meta("local_var_constraints", constraints)

	if node.has_meta("local_var_debug"):
		var debug_map: Dictionary = node.get_meta("local_var_debug")
		if debug_map.has(old_name):
			var debug_value: Variant = debug_map[old_name]
			debug_map.erase(old_name)
			debug_map[new_name] = debug_value
			node.set_meta("local_var_debug", debug_map)

	return true

