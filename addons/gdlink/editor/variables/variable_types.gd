@tool
extends RefCounted
## Variable value types shared by the local and global variable panels and managers.

const TIMER := "Timer"
const TIMER_DEFAULT_DURATION := 10.0
const TIMER_FORMATS := ["Raw Milliseconds", "Seconds", "MM:SS", "MM:SS.mmm", "HH:MM:SS"]


## The GDLink variable type for a value ("Boolean", "Vector3", "Timer", ...), or "" when GDLink has none for it.
static func infer(value: Variant) -> String:
	if value is Dictionary:
		return TIMER if value.has("mode") and value.has("elapsed_seconds") else ""
	match typeof(value):
		TYPE_BOOL: return "Boolean"
		TYPE_INT: return "Integer"
		TYPE_FLOAT: return "Float"
		TYPE_STRING: return "String"
		TYPE_VECTOR2: return "Vector2"
		TYPE_VECTOR3: return "Vector3"
		TYPE_VECTOR4: return "Vector4"
		TYPE_COLOR: return "Color"
		TYPE_ARRAY: return "Array"
		TYPE_TRANSFORM2D: return "Transform2D"
		TYPE_TRANSFORM3D: return "Transform3D"
	return ""


## A fresh timer value: counting up or down, stopped at zero.
static func make_timer(timer_mode: String = "Count Up", duration_seconds: float = TIMER_DEFAULT_DURATION,
		format: String = "MM:SS") -> Dictionary:
	return {
		"mode": "Count Down" if timer_mode == "Count Down" else "Count Up",
		"format": format if format in TIMER_FORMATS else "MM:SS",
		"duration_seconds": max(duration_seconds, 0.0),
		"elapsed_seconds": 0.0,
		"running": false,
		"paused": false,
		"capture_elapsed_seconds": 0.0,
		"capture_previous_elapsed_seconds": 0.0,
		"capture_token": 0
	}


## A complete timer value from a saved one; missing or invalid fields take their defaults.
static func normalize_timer(value: Variant, timer_mode: String = "Count Up",
		duration_seconds: float = TIMER_DEFAULT_DURATION) -> Dictionary:
	var normalized := make_timer(timer_mode, duration_seconds)
	if value is Dictionary:
		var src: Dictionary = value
		normalized["mode"] = "Count Down" if str(src.get("mode", normalized["mode"])) == "Count Down" else "Count Up"
		normalized["format"] = str(src.get("format", normalized["format"]))
		normalized["running"] = bool(src.get("running", normalized["running"]))
		normalized["paused"] = bool(src.get("paused", normalized["paused"]))
		normalized["capture_token"] = int(src.get("capture_token", normalized["capture_token"]))
		for key in ["duration_seconds", "elapsed_seconds", "capture_elapsed_seconds", "capture_previous_elapsed_seconds"]:
			normalized[key] = max(float(src.get(key, normalized[key])), 0.0)
	return normalized
