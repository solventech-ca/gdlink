@tool
extends RefCounted

const CLIPBOARD_VERSION := "1.3"
const CLIPBOARD_MAX_BYTES := 1048576
const CLIPBOARD_MAX_DEPTH := 18
const CLIPBOARD_MAX_ARRAY_ITEMS := 512
const CLIPBOARD_MAX_DICT_KEYS := 256

static func _canonicalize_variant(value: Variant) -> String:
	if value is Dictionary:
		var keys: Array = value.keys()
		keys.sort()
		var parts: Array[String] = []
		for key in keys:
			parts.append("%s:%s" % [JSON.stringify(str(key)), _canonicalize_variant(value[key])])
		return "{%s}" % ",".join(parts)
	if value is Array:
		var parts: Array[String] = []
		for item in value:
			parts.append(_canonicalize_variant(item))
		return "[%s]" % ",".join(parts)
	return JSON.stringify(value)

static func _clipboard_payload_hash(payload: Dictionary) -> String:
	return _canonicalize_variant(payload).sha256_text()

static func _json_normalized_dictionary(value: Dictionary) -> Dictionary:
	# Hash the same JSON-shaped values that paste will verify after parsing the
	# system clipboard. This avoids false rejects from Variant-only distinctions
	# that JSON erases, such as 1.0 becoming 1 during a clipboard round trip.
	var json := JSON.new()
	if json.parse(JSON.stringify(value)) != OK:
		return value.duplicate(true)
	var parsed = json.get_data()
	return parsed if parsed is Dictionary else value.duplicate(true)

static func _wrap_clipboard_payload(payload: Dictionary) -> Dictionary:
	var safe_payload := _json_normalized_dictionary(payload.duplicate(true))
	return {
		"gdlink_clipboard": true,
		"version": CLIPBOARD_VERSION,
		"payload": safe_payload,
		"integrity": {
			"algorithm": "sha256-canonical-json",
			"payload_hash": _clipboard_payload_hash(safe_payload)
		}
	}

static func _validate_clipboard_shape(value: Variant, depth: int = 0) -> bool:
	if depth > CLIPBOARD_MAX_DEPTH:
		return false
	if value is Dictionary:
		if value.size() > CLIPBOARD_MAX_DICT_KEYS:
			return false
		for key in value.keys():
			if str(key).length() > 128:
				return false
			if not _validate_clipboard_shape(value[key], depth + 1):
				return false
		return true
	if value is Array:
		if value.size() > CLIPBOARD_MAX_ARRAY_ITEMS:
			return false
		for item in value:
			if not _validate_clipboard_shape(item, depth + 1):
				return false
		return true
	if value is String:
		return value.length() <= CLIPBOARD_MAX_BYTES
	return true

static func _extract_verified_clipboard_payload(raw_text: String) -> Dictionary:
	if raw_text.length() > CLIPBOARD_MAX_BYTES:
		return {"ok": false, "reason": "Clipboard JSON is too large"}
	var json := JSON.new()
	if json.parse(raw_text) != OK:
		return {"ok": false, "reason": "Clipboard does not contain valid GDLink JSON"}
	var parsed = json.get_data()
	if not (parsed is Dictionary) or not bool(parsed.get("gdlink_clipboard", false)):
		return {"ok": false, "reason": "Clipboard is not a GDLink payload"}
	if str(parsed.get("version", "")) != CLIPBOARD_VERSION:
		return {"ok": false, "reason": ("Clipboard payload version is unsupported; recopy the bricks with the current "
				+ "GDLink version")}
	if not _validate_clipboard_shape(parsed):
		return {"ok": false, "reason": "Clipboard JSON exceeds safe nesting or item limits"}

	var payload: Variant = parsed.get("payload", {})
	var integrity: Variant = parsed.get("integrity", {})
	if (not parsed.has("payload") or not parsed.has("integrity") or not (payload is Dictionary)
			or not (integrity is Dictionary)):
		return {"ok": false, "reason": ("Clipboard payload is missing integrity metadata; recopy the bricks with the "
				+ "current GDLink version")}
	if str(integrity.get("algorithm", "")) != "sha256-canonical-json":
		return {"ok": false, "reason": "Clipboard integrity algorithm is unsupported"}
	var expected_hash := str(integrity.get("payload_hash", ""))
	if expected_hash.length() != 64 or expected_hash != _clipboard_payload_hash(payload):
		return {"ok": false, "reason": "Clipboard integrity check failed"}
	if not payload.has("bricks") or not (payload.get("bricks") is Array):
		return {"ok": false, "reason": "Clipboard payload has no brick list"}
	if not payload.has("connections") or not (payload.get("connections") is Array):
		return {"ok": false, "reason": "Clipboard payload has no connection list"}
	return {"ok": true, "payload": payload}



## What a paste or preset would do beyond adding plain bricks, one line each (empty: nothing to confirm). Bricks that
## run project code or call engine methods by name, and global variables the paste would add to Project Settings.
## The editor shows these lines and asks once before inserting.
static func paste_review(payload: Dictionary, existing_globals: Dictionary) -> PackedStringArray:
	var lines := PackedStringArray()
	var bricks: Variant = payload.get("bricks", [])
	if bricks is Array:
		for brick in bricks:
			if not (brick is Dictionary):
				continue
			var props: Dictionary = brick.get("properties", {}) if brick.get("properties", {}) is Dictionary else {}
			var brick_type := str(brick.get("brick_type", ""))
			if brick_type == "GDScript" or str(props.get("gate_type", "")) == "GDScript":
				var function := str(props.get("function_name", "")).strip_edges()
				lines.append("GDScript gate: runs %s() from %s" % [function if function != "" else "evaluate",
					str(props.get("script_path", "")) if str(props.get("script_path", "")) != "" else "(no script set)"])
			elif brick_type == "Group" and str(props.get("operation", "")) == "Call Method":
				lines.append("Group: calls %s() on every node in group '%s'" % [str(props.get("method_name", "")),
						str(props.get("group_name", ""))])
	var variables: Variant = payload.get("variables", {})
	var globals: Variant = variables.get("global", {}) if variables is Dictionary else {}
	if globals is Dictionary:
		var added := PackedStringArray()
		for var_name in globals.keys():
			if not existing_globals.has(var_name):
				added.append(str(var_name))
		if not added.is_empty():
			added.sort()
			lines.append("Adds global variable%s to Project Settings: %s" % ["" if added.size() == 1 else "s", ", ".join(added)])
	return lines
