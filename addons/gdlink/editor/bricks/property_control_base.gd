@tool
extends RefCounted

## Factory access and numeric inputs shared by property rows and variable bindings.
var _factory_ref: WeakRef  # the owning BrickFactory (weak: the factory holds this object)
var _f:
	get:
		return _factory_ref.get_ref()


func _init(factory) -> void:
	_factory_ref = weakref(factory)

## Create EditorSpinSlider (editor) or SpinBox (headless fallback).
## EditorSpinSlider is editor-only and returns null in headless mode.
func _create_spin_slider() -> Range:
	if Engine.is_editor_hint():
		var spin = EditorSpinSlider.new()
		if spin:
			return spin
	return SpinBox.new()

## Set EditorSpinSlider-specific properties (hide_slider, label) safely.
func _set_spin_property(spin: Range, prop: String, value) -> void:
	if spin is EditorSpinSlider:
		spin.set(prop, value)
