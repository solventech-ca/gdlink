@tool
extends RefCounted

## Text shared by the local and global variable editors.
static func _format_transform_preview(value: Variant) -> String:
	if value is Transform2D:
		var origin: Vector2 = value.get_origin()
		var scale: Vector2 = value.get_scale()
		var rotation: float = rad_to_deg(value.get_rotation())
		return "Identity Transform2D" if value == Transform2D.IDENTITY else "pos=%s rot=%.2f deg scale=%s" % [origin,
				rotation, scale]
	if value is Transform3D:
		var origin_3d: Vector3 = value.origin
		var scale_3d: Vector3 = value.basis.get_scale()
		return "Identity Transform3D" if value == Transform3D.IDENTITY else "origin=%s scale=%s" % [origin_3d, scale_3d]
	return str(value)

static func preview(value: Variant) -> String:
	if value is Array:
		return var_to_str(value)
	if value is Transform2D or value is Transform3D:
		return _format_transform_preview(value)
	return str(value)

static func edit_text(value: Variant, var_type: String) -> String:
	match var_type:
		"Array":
			return var_to_str(value) if value is Array else "[]"
		"Transform2D":
			return "" if value == Transform2D.IDENTITY else var_to_str(value)
		"Transform3D":
			return "" if value == Transform3D.IDENTITY else var_to_str(value)
	return str(value)

static func parse_array_literal(text: String) -> Array:
	var value_text := text.strip_edges()
	if value_text.is_empty():
		return []
	var parsed = GDLinkEditorGraph.parse_value(value_text)
	if parsed is Array:
		return parsed
	var out: Array = []
	for raw_part in value_text.split(",", false):
		var part := raw_part.strip_edges()
		var item = GDLinkEditorGraph.parse_value(part)
		if item == null and part.to_lower() != "null":
			item = part.trim_prefix("\"").trim_suffix("\"").trim_prefix("'").trim_suffix("'")
		out.append(item)
	return out
