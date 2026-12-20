@tool
extends RefCounted

## LimitSpinFactory
## Shared helpers for creating consistent min/max sliders used by
## the Local and Global variable panels.

static func create(default_value: float) -> Range:
	var spin: Range
	if _supports_editor_slider():
		var slider := EditorSpinSlider.new()
		slider.hide_slider = false
		slider.allow_greater = true
		slider.allow_lesser = true
		spin = slider
	else:
		var spinbox := SpinBox.new()
		spinbox.allow_greater = true
		spinbox.allow_lesser = true
		spin = spinbox

	spin.min_value = -999999.0
	spin.max_value = 999999.0
	spin.step = 0.1
	spin.value = default_value
	spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	spin.custom_minimum_size = Vector2(120, 0)
	return spin

static func create_compact() -> Range:
	if _supports_editor_slider():
		var spin := EditorSpinSlider.new()
		spin.hide_slider = true
		return spin
	return SpinBox.new()


static func set_enabled(spin: Range, enabled: bool) -> void:
	if not spin:
		return
	if spin.has_method("set_editable"):
		spin.call("set_editable", enabled)
	elif spin is SpinBox:
		spin.editable = enabled
	if spin.has_method("set_read_only"):
		spin.call("set_read_only", not enabled)
	spin.mouse_filter = Control.MOUSE_FILTER_STOP if enabled else Control.MOUSE_FILTER_IGNORE
	spin.focus_mode = Control.FOCUS_ALL if enabled else Control.FOCUS_NONE
	spin.modulate = Color(1, 1, 1, 1) if enabled else Color(1, 1, 1, 0.5)


static func _supports_editor_slider() -> bool:
	return Engine.is_editor_hint() and ClassDB.class_exists("EditorSpinSlider")
