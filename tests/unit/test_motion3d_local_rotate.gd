extends GutTest

# Motion3D rotate with Local Space turns around the body's OWN axes (a crawler on a wall
# must be able to turn, not only move forward). Node3D.rotate_y turns around the parent's Y, which
# for a body on a wall (its up pointing sideways) is a roll, not a turn.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _turn(mode: String, tilt_deg: float, use_local: bool) -> Array:
	var root := Node3D.new()
	add_child_autofree(root)
	var body: Node3D = CharacterBody3D.new() if mode == "Character" else Node3D.new()
	root.add_child(body)
	body.rotation_degrees = Vector3(tilt_deg, 0, 0)   # 90 = standing on a wall, its up pointing along world -Z
	await get_tree().physics_frame
	var up0 := body.global_basis.y
	var fwd0 := -body.global_basis.z
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	body.add_child(rt)
	for f in 30:
		rt.execute_executor({"name": "turn", "category": "Executor", "brick_type": "Motion3D", "properties": {
			"motion_type": "rotate", "physics_mode": mode, "vector": Vector3(0, 1, 0), "speed": 90.0,
			"use_local_space": use_local}})
		await get_tree().physics_frame
	var out := [rad_to_deg(up0.angle_to(body.global_basis.y)), rad_to_deg(fwd0.angle_to(-body.global_basis.z))]
	root.free()
	return out

func test_local_rotate_turns_round_the_bodys_own_up():
	for mode in ["Simple", "Character"]:
		var flat: Array = await _turn(mode, 0.0, true)
		var wall: Array = await _turn(mode, 90.0, true)
		var world: Array = await _turn(mode, 90.0, false)
		gut.p("%s: flat turned %.0f deg (up moved %.1f); on a wall, local: turned %.0f deg (up moved %.1f); world axis: up moved %.0f deg" % [mode, flat[1], flat[0], wall[1], wall[0], world[0]])
		assert_gt(flat[1], 10.0, "%s: turns on the floor" % mode)
		assert_lt(flat[0], 0.5, "%s: on the floor its up stays put" % mode)
		assert_gt(wall[1], 10.0, "%s: on a wall Local turns the body" % mode)
		assert_lt(wall[0], 0.5, "%s: ... round its own up (no roll off the wall)" % mode)
		assert_gt(world[0], 10.0, "%s: scenario check - the world Y axis rolls a body on a wall" % mode)
