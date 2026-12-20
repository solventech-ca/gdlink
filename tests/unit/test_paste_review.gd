extends "res://addons/gut/test.gd"
## A paste or preset that brings bricks able to run project code or call methods by name, or that adds global
## variables to Project Settings, is listed for the user before it is inserted (threat model F2, F6).

const EditorClipboard = preload("res://addons/gdlink/editor/clipboard/editor_clipboard.gd")


func _brick(brick_type: String, category: String, props: Dictionary) -> Dictionary:
	return {"brick_type": brick_type, "category": category, "properties": props}


func test_plain_bricks_need_no_confirmation():
	var payload := {"bricks": [_brick("Keyboard", "Listener", {}), _brick("AND", "Gate", {"gate_type": "AND"}),
		_brick("PRINT", "Executor", {"message": "hi"}), _brick("Group", "Executor", {"operation": "Add to Group"})],
		"variables": {"local": {"x": {}}, "global": {"score": {}}}}
	assert_eq(EditorClipboard.paste_review(payload, {"score": {}}).size(), 0, "plain bricks and existing globals pass")


func test_code_calling_bricks_are_listed():
	var payload := {"bricks": [
		_brick("GDScript", "Gate", {"script_path": "res://ai.gd", "function_name": "should_attack"}),
		_brick("Group", "Executor", {"operation": "Call Method", "method_name": "explode", "group_name": "enemies"})]}
	var lines := EditorClipboard.paste_review(payload, {})
	assert_eq(lines.size(), 2)
	assert_string_contains(lines[0], "should_attack() from res://ai.gd")
	assert_string_contains(lines[1], "explode() on every node in group 'enemies'")


func test_new_global_variables_are_listed():
	var payload := {"bricks": [], "variables": {"global": {"lives": {}, "score": {}, "coins": {}}}}
	var lines := EditorClipboard.paste_review(payload, {"score": {}})
	assert_eq(lines.size(), 1)
	assert_string_contains(lines[0], "coins, lives", "only the new ones, sorted")


func test_malformed_payload_does_not_crash():
	assert_eq(EditorClipboard.paste_review({"bricks": "nope", "variables": 3}, {}).size(), 0)
	assert_eq(EditorClipboard.paste_review({"bricks": [1, null, {"properties": "x"}]}, {}).size(), 0)
