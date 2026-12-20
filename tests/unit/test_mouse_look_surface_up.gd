extends GutTest

# Mouse Look Yaw Axis (on a wall or upside down the camera must still turn
# with the player: no lost turning on walls, no inverted turning upside down).
# The right stick drives the look (injected joypad events, as in test_mouse_look_gamepad.gd).

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _stick(x: float) -> void:
	for pair in [[JOY_AXIS_RIGHT_X, x], [JOY_AXIS_RIGHT_Y, 0.0]]:
		var e := InputEventJoypadMotion.new()
		e.device = 0
		e.axis = pair[0]
		e.axis_value = pair[1]
		Input.parse_input_event(e)
	await get_tree().process_frame
	await get_tree().physics_frame

func _look(rt: GDLinkRuntimeCompat, extra := {}) -> void:
	rt.execute_executor({"name": "look", "category": "Executor", "brick_type": "Mouse", "properties": {
		"mode": "Mouse Look", "activation": "Always", "capture_mouse": false, "axis_mapping": "Horizontal"}.merged(extra, true)})

# A creature on a wall (its up = world +X): Own Up turns it on the wall; Parent Up rolls it off its surface.
func test_own_up_turns_a_creature_on_its_wall():
	var results := {}
	for mode in ["Parent Up", "Own Up"]:
		var bug := Node3D.new()
		add_child_autofree(bug)
		bug.basis = Basis(Vector3(0, 0, 1), -PI / 2)   # up -> +X
		var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
		bug.add_child(rt)
		var up0 := bug.global_basis.y
		var fwd0 := -bug.global_basis.z
		await _stick(1.0)
		for f in 30: _look(rt, {"yaw_axis": mode})
		results[mode] = [rad_to_deg(bug.global_basis.y.angle_to(up0)), rad_to_deg(fwd0.angle_to(-bug.global_basis.z))]
	await _stick(0.0)
	gut.p("on a wall, 30 ticks of stick: Parent Up tilts its up %.1f deg; Own Up tilts it %.2f deg and turns %.1f deg" % [
		results["Parent Up"][0], results["Own Up"][0], results["Own Up"][1]])
	assert_gt(results["Parent Up"][0], 10.0, "Parent Up (as before) rolls a creature standing on a wall")
	assert_lt(results["Own Up"][0], 0.1, "Own Up keeps it on its wall")
	assert_gt(results["Own Up"][1], 10.0, "and turns it")

# A top-level camera pivot whose character is upside down: Follow Node Up stands it on the ceiling too (keeping its
# heading), and the stick then turns it the same way round the character as on the floor - not inverted.
func test_follow_node_up_stands_the_orbit_on_the_characters_surface():
	var bug := Node3D.new()
	add_child_autofree(bug)
	var pivot := Node3D.new()
	bug.add_child(pivot)
	pivot.top_level = true
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	pivot.add_child(rt)
	var props := {"yaw_axis": "Follow Node Up", "up_node": "..", "up_follow_speed": 10.0}
	# On the floor: the stick turns it about +Y; record which way
	await _stick(1.0)
	var f0 := -pivot.global_basis.z
	for f in 10: _look(rt, props)
	var turn_floor := f0.cross(-pivot.global_basis.z).dot(bug.global_basis.y)
	await _stick(0.0)
	# Upside down: it follows within a second, smoothly (not in one tick)
	bug.basis = Basis(Vector3(0, 0, 1), PI)
	_look(rt, props)
	var after_one := rad_to_deg(pivot.global_basis.y.angle_to(bug.global_basis.y))
	for f in Engine.physics_ticks_per_second: _look(rt, props)   # one second
	var after_second := rad_to_deg(pivot.global_basis.y.angle_to(bug.global_basis.y))
	await _stick(1.0)
	var f1 := -pivot.global_basis.z
	for f in 10: _look(rt, props)
	var turn_ceiling := f1.cross(-pivot.global_basis.z).dot(bug.global_basis.y)
	await _stick(0.0)
	gut.p("upside down: %.1f deg off after one tick, %.2f deg after a second; turn about the character's up: floor %.3f, ceiling %.3f" % [
		after_one, after_second, turn_floor, turn_ceiling])
	assert_gt(after_one, 90.0, "it follows smoothly, not in one tick")
	assert_lt(after_second, 1.0, "standing on the ceiling with its character after a second")
	assert_gt(absf(turn_floor), 0.01, "on the floor the stick turns it")
	assert_gt(turn_ceiling * turn_floor, 0.0, "upside down it turns the same way round its character (not inverted)")
