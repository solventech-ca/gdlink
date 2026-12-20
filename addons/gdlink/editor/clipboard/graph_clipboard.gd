@tool
extends RefCounted

const EditorClipboard = preload("res://addons/gdlink/editor/clipboard/editor_clipboard.gd")
const VariableTypes = preload("res://addons/gdlink/editor/variables/variable_types.gd")

var _editor: Control
var clipboard_data: Dictionary = {}  # For copy/paste logic bricks
var _is_pasting: bool = false # Protection against double-paste from rapid shortcuts

func _init(editor: Control) -> void:
	_editor = editor

func _encode_clipboard_variable_value(value: Variant) -> String:
	return var_to_str(value)

func _infer_clipboard_variable_type(value: Variant) -> String:
	var inferred: String = VariableTypes.infer(value)
	return inferred if inferred != "" else type_string(typeof(value))

func _collect_clipboard_variable_references(bricks: Array) -> Dictionary:
	return GDLinkEditorGraph.collect_variable_references(bricks)

func _collect_clipboard_variables(bricks: Array) -> Dictionary:
	var refs := _collect_clipboard_variable_references(bricks)
	var payload := {"local": {}, "global": {}}
	var local_node: Node = _editor.clipboard_variable_node()
	if local_node:
		var local_vars: Dictionary = local_node.get_meta("local_variables", {})
		var local_types: Dictionary = local_node.get_meta("local_var_types", {})
		var local_constraints: Dictionary = local_node.get_meta("local_var_constraints", {})
		var local_debug: Dictionary = local_node.get_meta("local_var_debug", {})
		for var_name in refs["local"].keys():
			if not local_vars.has(var_name):
				continue
			var value: Variant = local_vars[var_name]
			var entry := {
				"type": str(local_types.get(var_name, _infer_clipboard_variable_type(value))),
				"value": _encode_clipboard_variable_value(value)
			}
			if local_constraints.has(var_name):
				entry["constraints"] = local_constraints[var_name]
			if bool(local_debug.get(var_name, false)):
				entry["debug"] = true
			payload["local"][var_name] = entry
	var global_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
	if global_vars is Dictionary:
		for var_name in refs["global"].keys():
			if not global_vars.has(var_name):
				continue
			var data = global_vars[var_name]
			var value: Variant = data.get("value", "") if data is Dictionary else data
			var entry: Dictionary = (data.duplicate(true)
					if data is Dictionary else {"type": _infer_clipboard_variable_type(value)})
			entry["value"] = _encode_clipboard_variable_value(value)
			payload["global"][var_name] = entry
	return payload

## Ctrl+D: copy the selection into GDLink's own clipboard (the system clipboard is left alone) and paste it.
func _duplicate_selected_bricks() -> void:
	if _editor.selected_bricks.is_empty() or _is_pasting:
		return
	_on_copy_pressed(false)
	if clipboard_data.is_empty():
		return
	_is_pasting = true
	await _paste_clipboard_data("Duplicate")
	_is_pasting = false

## Copy selected bricks to GDLink's clipboard and, unless duplicating, the system clipboard (for other projects).
func _on_copy_pressed(to_system_clipboard := true):

	if not _editor.has_edit_target():
		return

	var bricks = []
	var connections_list = []

	# Determine what to copy based on selection priority:
	# 1. Whole states if frames are selected
	# 2. Individual selected bricks if no frames are selected
	# 3. Everything if nothing is selected (fallback)

	var states_data = {}
	var copy_targets = []
	if not _editor.selected_frames.is_empty():
		# State-level copy
		var states_mask = 0
		for frame in _editor.selected_frames:
			if frame.has_meta("state_index"):
				var state_idx = frame.get_meta("state_index")
				states_mask |= (1 << state_idx)

				# Include state metadata (name/color) in the clipboard.
				states_data[str(state_idx)] = _editor.clipboard_state(state_idx)

		# Collect all bricks belonging to these states
		for child in _editor.graph_edit.get_children():
			if child is GraphNode:
				var brick_mask = int(child.properties.get("state_mask", 1))
				if (brick_mask & states_mask) != 0:
					copy_targets.append(child)
	elif not _editor.selected_bricks.is_empty():
		# Individual brick copy
		copy_targets = _editor.selected_bricks
	else:
		# Fallback: copy all visible bricks
		for child in _editor.graph_edit.get_children():
			if child is GraphNode:
				copy_targets.append(child)

	# Sort by category, then Y, so the paste keeps its order.
	copy_targets.sort_custom(func(a, b):
		var cat_a = a.category
		var cat_b = b.category
		if cat_a != cat_b:
			# Sort by category order: Listener < Gate < Executor
			var order = {"Listener": 0, "Gate": 1, "Executor": 2}
			return order.get(cat_a, 0) < order.get(cat_b, 0)
		return a.position_offset.y < b.position_offset.y
	)

	# Serialize the targets
	var target_names = {}
	for brick in copy_targets:
		bricks.append(_editor.brick_factory.serialize_brick(brick))
		target_names[brick.name] = true

	# Only copy connections between THE SELECTED bricks
	for conn in _editor.graph_edit.get_connection_list():
		if target_names.has(conn.from_node) and target_names.has(conn.to_node):
			connections_list.append({
				"from_brick": conn.from_node,
				"from_port": conn.from_port,
				"to_brick": conn.to_node,
				"to_port": conn.to_port
			})

	clipboard_data = {
		"gdlink_clipboard": true,
		"version": EditorClipboard.CLIPBOARD_VERSION, # Variable payloads + state metadata
		"bricks": bricks,
		"connections": connections_list,
		"states_data": states_data, # Include captured state names/colors
		"variables": _collect_clipboard_variables(bricks)
	}

	# Put the hashed payload envelope on the system clipboard for cross-project paste (not for Duplicate).
	if not to_system_clipboard:
		return
	var json_str = JSON.stringify(EditorClipboard._wrap_clipboard_payload(clipboard_data), "\t")
	DisplayServer.clipboard_set(json_str)


## Paste bricks from internal clipboard or system clipboard
func _on_paste_pressed():
	if _is_pasting:
		return

	_is_pasting = true

	# Always check system clipboard (not just when internal is empty).
	# Cross-project paste requires reading the system clipboard even when we have
	# stale internal data from a previous copy in this session.
	var system_text = DisplayServer.clipboard_get()
	if not system_text.is_empty() and system_text.begins_with("{"):
		var verified := EditorClipboard._extract_verified_clipboard_payload(system_text)
		if bool(verified.get("ok", false)):
			clipboard_data = _convert_json_types(verified.get("payload", {}))
		elif system_text.find("gdlink_clipboard") != -1:
			push_warning("Rejected GDLink clipboard payload: %s" % str(verified.get("reason", "unknown integrity failure")))

	if clipboard_data.is_empty() or not clipboard_data.has("bricks"):
		push_warning("Clipboard is empty - use Copy first")
		_is_pasting = false # reset, or paste stays locked
		return

	await _paste_clipboard_data("Paste")
	_is_pasting = false


## Insert clipboard_data into the active edit state with fresh brick ids. Shared by Ctrl+V and the Presets menu;
## the caller owns _is_pasting. The edit itself is GraphEditCommands.paste_payload. A payload that brings code-calling
## bricks or new global variables is shown to the user first (EditorClipboard.paste_review).
func _paste_clipboard_data(undo_label: String) -> void:
	var global_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
	var review := EditorClipboard.paste_review(clipboard_data, global_vars if global_vars is Dictionary else {})
	if not review.is_empty():
		var accepted: bool = await _editor.confirm_paste(undo_label, review)
		if not accepted:
			return
	await _editor.edits.paste_payload(clipboard_data, undo_label)

## Paste a preset's payload into the active edit state. Same path as Ctrl+V, so the
## bricks get fresh ids, land in the edit state and are one undo step.
func _insert_preset(entry: Dictionary) -> void:
	if not _editor.has_edit_target():
		push_warning("Select a node with a GDLink graph before inserting a preset")
		return
	if _is_pasting:
		return
	var payload: Dictionary = entry.get("payload", {})
	if payload.is_empty() or not payload.has("bricks"):
		push_warning("Preset '%s' has no bricks" % str(entry.get("name", "")))
		return
	_is_pasting = true
	clipboard_data = _convert_json_types(payload.duplicate(true))
	await _paste_clipboard_data("Insert preset")
	_is_pasting = false

## Convert JSON-parsed string representations back to Godot types (Vector2, Vector3, Color)
func _convert_json_types(data: Dictionary) -> Dictionary:
	var result = data.duplicate(true)

	if result.has("bricks"):
		for brick in result["bricks"]:
			# Convert position string "(x, y)" back to Vector2
			if brick.has("position") and brick["position"] is String:
				brick["position"] = _parse_vector2(brick["position"])
			# Convert size string back to Vector2
			if brick.has("size") and brick["size"] is String:
				brick["size"] = _parse_vector2(brick["size"])

			# Handle brick_color: Ensure it's a HEX STRING for creation logic
			# LogicBricksEditor._create_brick will parse this string later
			if brick.has("brick_color") and brick["brick_color"] != null:
				var color_val = brick["brick_color"]
				if color_val is Dictionary: # dict -> string
					var c = Color(color_val.get("r", 1), color_val.get("g", 1), color_val.get("b", 1), color_val.get("a", 1))
					brick["brick_color"] = c.to_html()
				elif color_val is Color: # color -> string
					brick["brick_color"] = color_val.to_html()
				# If it's already a String, leave it alone (it's what we want)

			# Convert properties that might have vectors or colors
			if brick.has("properties"):
				var props = brick["properties"]
				for key in props.keys():
					if props[key] is String:
						var s = props[key] as String
						if s.begins_with("(") and s.ends_with(")"):
							var parts = s.trim_prefix("(").trim_suffix(")").split(",")
							if parts.size() == 2:
								props[key] = _parse_vector2(s)
							elif parts.size() == 3:
								props[key] = _parse_vector3(s)
							elif parts.size() == 4:
								# Color(r, g, b, a) — 4 components
								props[key] = Color(
									float(parts[0].strip_edges()),
									float(parts[1].strip_edges()),
									float(parts[2].strip_edges()),
									float(parts[3].strip_edges())
								)

	return result


## Parse '(x, y)' string to Vector2
func _parse_vector2(s: String) -> Vector2:
	var clean = s.trim_prefix("(").trim_suffix(")")
	var parts = clean.split(",")
	if parts.size() >= 2:
		return Vector2(float(parts[0].strip_edges()), float(parts[1].strip_edges()))
	return Vector2.ZERO


## Parse '(x, y, z)' string to Vector3
func _parse_vector3(s: String) -> Vector3:
	var clean = s.trim_prefix("(").trim_suffix(")")
	var parts = clean.split(",")
	if parts.size() >= 3:
		return Vector3(float(parts[0].strip_edges()), float(parts[1].strip_edges()), float(parts[2].strip_edges()))
	return Vector3.ZERO
