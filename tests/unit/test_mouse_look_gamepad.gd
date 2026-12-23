extends GutTest

# Mouse Look also turns with the right stick (the right
# joystick controls the camera). The pad state comes from injected joypad events (headless has no pad; Input keeps the state anyway).

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _stick(x: float, y: float) -> void:
	for pair in [[JOY_AXIS_RIGHT_X, x], [JOY_AXIS_RIGHT_Y, y]]:
		var e := InputEventJoypadMotion.new()
		e.device = 0
		e.axis = pair[0]
		e.axis_value = pair[1]
		Input.parse_input_event(e)

func _look(rt: GDLinkRuntimeCompat, extra := {}) -> void:
	rt.execute_executor({"name": "look", "category": "Executor", "brick_type": "Mouse", "properties": {
		"mode": "Mouse Look", "activation": "Always", "capture_mouse": false, "min_pitch": -60.0, "max_pitch": 60.0}.merged(extra, true)})

func test_right_stick_turns_the_view():
	var yaw := Node3D.new()
	add_child_autofree(yaw)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	yaw.add_child(rt)
	_stick(1.0, 0.0)
	await get_tree().process_frame   # injected input applies on the next frame
	await get_tree().physics_frame   # (and is flushed by then even when the frame timing differs - this flaked)
	for f in 30: _look(rt)
	var turned := rad_to_deg(absf(yaw.rotation.y))
	_stick(0.1, 0.0)   # inside the dead zone
	await get_tree().process_frame
	await get_tree().physics_frame
	var before := yaw.rotation.y
	for f in 30: _look(rt)
	var drift := rad_to_deg(absf(yaw.rotation.y - before))
	_stick(1.0, 0.0)
	await get_tree().process_frame
	await get_tree().physics_frame
	var before_off := yaw.rotation.y
	for f in 30: _look(rt, {"gamepad_look": false})
	var off := rad_to_deg(absf(yaw.rotation.y - before_off))
	_stick(0.0, 0.0)
	gut.p("right stick: 30 ticks at full tilt turned %.1f deg; inside the dead zone %.2f deg; Gamepad Look off %.2f deg" % [turned, drift, off])
	var expected: float = 120.0 * 30.0 * rt._adapter.runtime._tick_delta   # Stick Speed 120 deg/s over 30 logic ticks
	assert_almost_eq(turned, expected, 1.0, "120 deg/s at full tilt")
	assert_lt(drift, 0.01, "dead zone ignores a resting stick")
	assert_lt(off, 0.01, "Gamepad Look off ignores the stick")

# Pad Button: a held pad button counts as the look's mouse
# button - a Right Click look (the WoW steer) also runs while LB is held; a Not Right Click look (the orbit) pauses.
func _button(b: JoyButton, down: bool) -> void:
	var e := InputEventJoypadButton.new()
	e.device = 0
	e.button_index = b
	e.pressed = down
	Input.parse_input_event(e)

func test_pad_button_stands_in_for_the_mouse_button():
	var steer := Node3D.new()
	add_child_autofree(steer)
	var rs: GDLinkRuntimeCompat = RuntimeCompat.new()
	steer.add_child(rs)
	var orbit := Node3D.new()
	add_child_autofree(orbit)
	var ro: GDLinkRuntimeCompat = RuntimeCompat.new()
	orbit.add_child(ro)
	_stick(1.0, 0.0)
	await get_tree().process_frame
	for f in 10:
		_look(rs, {"activation": "Right Click", "gamepad_button": "LB"})
		_look(ro, {"activation": "Not Right Click", "gamepad_button": "LB"})
	var steer_free := absf(steer.rotation.y)
	var orbit_free := absf(orbit.rotation.y)
	_button(JOY_BUTTON_LEFT_SHOULDER, true)
	await get_tree().process_frame
	var s0 := steer.rotation.y
	var o0 := orbit.rotation.y
	for f in 10:
		_look(rs, {"activation": "Right Click", "gamepad_button": "LB"})
		_look(ro, {"activation": "Not Right Click", "gamepad_button": "LB"})
	var steer_lb := absf(steer.rotation.y - s0)
	var orbit_lb := absf(orbit.rotation.y - o0)
	_button(JOY_BUTTON_LEFT_SHOULDER, false)
	_stick(0.0, 0.0)
	gut.p("stick only: steer %.3f orbit %.3f rad; LB held: steer %.3f orbit %.3f rad" % [steer_free, orbit_free, steer_lb, orbit_lb])
	assert_lt(steer_free, 0.001, "without LB the steer look stays off")
	assert_gt(orbit_free, 0.01, "without LB the orbit look turns")
	assert_gt(steer_lb, 0.01, "LB held: the steer look turns")
	assert_lt(orbit_lb, 0.001, "LB held: the orbit pauses")
