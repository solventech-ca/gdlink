extends GutTest

# N14 (Servo face movement in 3D) found while building a 3D creature game.
# Spec: docs/specifications/executors/servo_executor.md "Face movement in 3D".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

const AXIS_VECTORS := {
	"-Z": Vector3(0, 0, -1),
	"+Z": Vector3(0, 0, 1),
	"+X": Vector3(1, 0, 0),
	"-X": Vector3(-1, 0, 0),
}

var _goal_count := 0

func _make_host(position := Vector3.ZERO) -> Array:
	var host := CharacterBody3D.new()
	add_child_autofree(host)
	host.global_position = position
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [host, runtime]

func _make_goal(position: Vector3) -> String:
	_goal_count += 1
	var goal := Node3D.new()
	goal.name = "ServoFaceGoal%d" % _goal_count
	add_child_autofree(goal)
	goal.global_position = position
	return goal.name

func _servo(runtime: GDLinkRuntimeCompat, props: Dictionary) -> void:
	var base := {"behavior_type": "Seek", "movement_mode": "Direct Steering", "physics_mode": "Velocity",
		"max_speed": 2.0, "max_force": 10.0}
	runtime.execute_executor({"name": "servo_face_test", "category": "Executor", "brick_type": "Servo",
		"properties": base.merged(props, true)})

func _forward_dot(host: Node3D, axis: String, goal_position: Vector3) -> float:
	var forward: Vector3 = (host.global_transform.basis * AXIS_VECTORS[axis]).normalized()
	var to_goal := goal_position - host.global_position
	to_goal.y = 0.0
	forward.y = 0.0
	return forward.normalized().dot(to_goal.normalized())

func test_off_by_default_keeps_orientation():
	var parts := _make_host()
	var host: CharacterBody3D = parts[0]
	var before := host.global_transform.basis
	_servo(parts[1], {"target_object": _make_goal(Vector3(5, 0, 0))})
	assert_gt(host.velocity.length(), 0.1, "Servo still moves the host")
	assert_true(host.global_transform.basis.is_equal_approx(before), "face_movement_3d off (default) must leave the basis untouched")

func test_each_forward_axis_faces_movement_instantly():
	for axis in AXIS_VECTORS.keys():
		for goal_position in [Vector3(5, 0, 0), Vector3(-5, 0, 0), Vector3(0, 0, 5), Vector3(0, 0, -5), Vector3(3, 0, -4)]:
			var parts := _make_host()
			_servo(parts[1], {"target_object": _make_goal(goal_position), "face_movement_3d": true,
				"forward_axis_3d": axis, "turn_rate": 0.0})
			assert_almost_eq(_forward_dot(parts[0], axis, goal_position), 1.0, 0.0006,
				"forward %s must face a goal at %s" % [axis, goal_position])

func test_turn_rate_limits_yaw_per_tick():
	var parts := _make_host()
	var host: CharacterBody3D = parts[0]
	var goal := _make_goal(Vector3(50, 0, 0))   # 90 deg right of -Z
	var step_deg := 90.0 * host.get_physics_process_delta_time()
	var props := {"target_object": goal, "face_movement_3d": true, "turn_rate": 90.0}
	_servo(parts[1], props)
	var first := rad_to_deg((host.global_transform.basis * Vector3(0, 0, -1)).angle_to(Vector3(0, 0, -1)))
	assert_gt(first, 0.0, "the host starts turning")
	assert_lt(first, step_deg * 2.0 + 0.01, "a call turns at most turn_rate * delta per physics tick it runs")
	for i in 300:
		_servo(parts[1], props)
	assert_almost_eq(_forward_dot(host, "-Z", Vector3(50, 0, 0)), 1.0, 0.0006, "the limited turn settles on the heading without overshoot")

func test_keeps_pitch_from_other_bricks():
	var parts := _make_host()
	var host: CharacterBody3D = parts[0]
	host.rotate_object_local(Vector3.RIGHT, deg_to_rad(15.0))   # e.g. a body tilt set by another brick
	var tilt_before := host.global_transform.basis.y.normalized().dot(Vector3.UP)
	_servo(parts[1], {"target_object": _make_goal(Vector3(-5, 0, 2)), "face_movement_3d": true, "turn_rate": 0.0})
	assert_almost_eq(host.global_transform.basis.y.normalized().dot(Vector3.UP), tilt_before, 0.0001, "only yaw about the up axis changes")
	assert_almost_eq(_forward_dot(host, "-Z", Vector3(-5, 0, 2)), 1.0, 0.0006, "the planar heading faces the movement")

func test_yaws_about_character_up_direction():
	var parts := _make_host()
	var host: CharacterBody3D = parts[0]
	host.up_direction = Vector3(1, 0, 0)   # walking on a wall whose surface faces +X
	host.basis = Basis(Vector3(0, 0, 1), deg_to_rad(-90.0))   # local +Y now along world +X
	_servo(parts[1], {"target_object": _make_goal(Vector3(0, 4, 0)), "face_movement_3d": true, "turn_rate": 0.0})
	var forward := (host.global_transform.basis * Vector3(0, 0, -1)).normalized()
	assert_almost_eq(forward.dot(Vector3.UP), 1.0, 0.0006, "heading is taken in the plane perpendicular to up_direction")
	assert_almost_eq(host.global_transform.basis.y.normalized().dot(Vector3(1, 0, 0)), 1.0, 0.0001, "the host stays aligned to its surface")

func test_expose_facing_3d_compass():
	var parts := _make_host()
	var host: CharacterBody3D = parts[0]
	_servo(parts[1], {"target_object": _make_goal(Vector3(0, 0, -5)), "expose_facing": true, "facing_prefix": "pet"})
	var locals: Dictionary = host.get_meta("local_variables", {})
	assert_eq(locals.get("pet_direction_4way"), "N", "-Z is north")
	assert_eq(locals.get("pet_direction_8way"), "N")
	assert_almost_eq((locals.get("pet_facing_vector", Vector3.ZERO) as Vector3).dot(Vector3(0, 0, -1)), 1.0, 0.0001)
	_servo(parts[1], {"target_object": _make_goal(Vector3(5, 0, 5)), "expose_facing": true, "facing_prefix": "pet"})
	locals = host.get_meta("local_variables", {})
	assert_eq(locals.get("pet_direction_8way"), "SE", "+X+Z is south-east")

# A pet bug (grounded CharacterBody3D, Servo Arrive in Velocity mode) following a player who jumps
# flew up after it. A grounded character steers in its walking plane and keeps its own velocity along up.
func test_grounded_character_steers_in_its_plane():
	var goal := _make_goal(Vector3(3, 2, 0))   # ahead and well above
	var g := _make_host()
	var grounded: CharacterBody3D = g[0]
	grounded.velocity = Vector3(0, -0.5, 0)   # its own fall
	_servo(g[1], {"target_object": goal})
	gut.p("servo toward a goal 2 m above: grounded velocity %s" % str(grounded.velocity))
	assert_lt(grounded.velocity.y, -0.4, "grounded: never steered upward (keeps falling)")
	assert_gt(grounded.velocity.x, 1.0, "grounded: still steers toward the goal in its plane")

# An enemy bug chasing the spider up a wall stopped short at its foot - with the goal nearly straight
# above, only a sliver of the velocity was left in the walking plane. It now moves in the plane at the speed it wants.
func test_grounded_character_keeps_its_speed_toward_a_goal_above():
	var goal := _make_goal(Vector3(0.1, 3, 0))   # almost straight above (on a wall just ahead)
	var g := _make_host()
	var grounded: CharacterBody3D = g[0]
	_servo(g[1], {"target_object": goal})
	var planar := Vector2(grounded.velocity.x, grounded.velocity.z).length()
	gut.p("servo toward a goal 3 m up, 0.1 m ahead: planar speed %.2f m/s (max 2)" % planar)
	assert_almost_eq(planar, 2.0, 0.05, "full speed toward the goal along the ground")
	assert_gt(grounded.velocity.x, 1.9, "heading for the goal's spot")

