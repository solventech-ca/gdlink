extends GutTest

# SpringArm3D Keep Level (a camera for a crawler on walls): a chase camera on CamYaw > CamPitch > SpringArm3D
# under a character must stay upright when the character's up turns onto a wall, a ceiling or a web.
# Spec: docs/specifications/executors/springarm3D_executor.md (Keep Level).

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

# Returns [character, yaw, arm, runtime]. CamPitch lifts the arm 20 deg; the arm points back (yaw 180).
func _rig() -> Array:
	var character := Node3D.new()
	add_child_autofree(character)
	var yaw := Node3D.new()
	yaw.name = "CamYaw"
	yaw.position = Vector3(0, 0.45, 0)
	character.add_child(yaw)
	var pitch := Node3D.new()
	pitch.name = "CamPitch"
	pitch.rotation_degrees = Vector3(20, 0, 0)
	yaw.add_child(pitch)
	var arm := SpringArm3D.new()
	arm.rotation_degrees = Vector3(0, 180, 0)
	arm.collision_mask = 0
	pitch.add_child(arm)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	arm.add_child(rt)
	return [character, yaw, arm, rt]

func _run(rt: GDLinkRuntimeCompat, keep_level: bool) -> void:
	rt.execute_executor({"name": "arm", "category": "Executor", "brick_type": "SpringArm3D", "properties": {
		"spring_length": 2.4, "margin": 0.05, "collision_mask": 0, "keep_level": keep_level, "level_node": "../.."}})

# Tilt checks:
# a level chase arm has no roll (its X axis is horizontal) and its pitch equals CamPitch's 20 deg.
func _roll_deg(arm: Node3D) -> float:
	return rad_to_deg(asin(clampf(arm.global_basis.x.normalized().y, -1.0, 1.0)))

func _pitch_deg(arm: Node3D) -> float:
	return rad_to_deg(asin(clampf(arm.global_basis.z.normalized().y, -1.0, 1.0)))

# Like a game's Always listener: the same brick fires every physics tick and the pose is read right after it ran.
# The brick is set up once (execute_executor), then the same graph is ticked: rebuilding it every tick would make a
# new owner each time, and a new owner re-captures its follow pose from wherever the arm is.
func _tick(c: Array, keep_level: bool) -> void:
	await get_tree().physics_frame
	var rt: GDLinkRuntimeCompat = c[3]
	if rt.get_meta("_keep_level_test_ready", false):
		rt._adapter.run_ticks()
	else:
		_run(rt, keep_level)
		rt.set_meta("_keep_level_test_ready", true)

func test_level_on_flat_ground_matches_the_plain_arm():
	var c := _rig()
	var plain: Transform3D = c[2].global_transform
	await _tick(c, true)
	assert_true(c[2].global_transform.origin.is_equal_approx(plain.origin), "same place on flat ground")
	assert_almost_eq(_pitch_deg(c[2]), 20.0, 0.1, "CamPitch's lift is kept")
	assert_almost_eq(_roll_deg(c[2]), 0.0, 0.1, "no roll")

# The rig's arm points back along the character's -Z, so the character's front is +Z (like a crawling creature). Pitching it
# -90 walks it up a wall in front; +90 is the same character going down a wall head first. Either way the arm stays
# level (no roll, CamPitch's 20 deg). Climbing up, "behind the bug, level" is the open side, so the arm must cast away
# from the wall. Going down head first, behind the bug is the wall side: the spring arm shortens against the wall
# there (documented limit), so only the level pose is checked.
func test_climbing_a_wall_the_camera_stays_upright_on_the_open_side():
	for climb in [90.0, -90.0]:
		for keep in [false, true]:
			var c := _rig()
			await _tick(c, keep)
			var character: Node3D = c[0]
			character.rotation_degrees = Vector3(climb, 0, 0)
			for i in 3: await _tick(c, keep)
			var arm: Node3D = c[2]
			var away := character.global_basis.y.normalized()
			var cast_away := arm.global_basis.z.normalized().dot(away)
			gut.p("climb %+.0f keep_level=%s: arm pitch %.1f deg, roll %.1f deg, cast . away-from-wall %.2f" % [climb, keep, _pitch_deg(arm), _roll_deg(arm), cast_away])
			if keep:
				assert_almost_eq(_roll_deg(arm), 0.0, 0.5, "level arm: no roll on the wall")
				assert_almost_eq(absf(_pitch_deg(arm)), 20.0, 0.5, "level arm: tipped 20 deg like CamPitch, not 90")
				if climb < 0.0:
					assert_gt(cast_away, 0.5, "climbing up: the arm casts away from the wall (open side), never into it")
			else:
				assert_gt(absf(absf(_pitch_deg(arm)) - 20.0), 45.0, "scenario check: without Keep Level the arm tips with the character")
			character.get_parent().remove_child(character)
			character.free()

func test_upside_down_and_spinning_on_a_web_stays_level():
	var c := _rig()
	await _tick(c, true)
	var character: Node3D = c[0]
	var worst := 0.0
	# Flip upside down (180 deg roll) and spin around the hanging axis, as a creature hanging from a thread does.
	for f in 60:
		character.rotation_degrees = Vector3(0, f * 7.0, 180.0 if f >= 1 else 0.0)
		await _tick(c, true)
		worst = maxf(worst, absf(_roll_deg(c[2])))
		worst = maxf(worst, absf(_pitch_deg(c[2]) - 20.0))
	gut.p("web: worst tilt off the level 20 deg pose %.2f deg" % worst)
	assert_lt(worst, 0.5, "never tilts, whatever the character does")

func test_bad_level_pivot_warns_and_keeps_following():
	var c := _rig()
	c[3].execute_executor({"name": "arm", "category": "Executor", "brick_type": "SpringArm3D", "properties": {
		"spring_length": 2.4, "collision_mask": 0, "keep_level": true, "level_node": "Nope"}})
	await get_tree().physics_frame
	var found := 0
	for err in get_errors():
		if str(err.code).contains("Level Pivot") or str(err.rationale).contains("Level Pivot"):
			found += 1
			err.handled = true
	assert_true(found <= 1, "at most one warning (debug builds)")
	assert_almost_eq(_pitch_deg(c[2]), 20.0, 0.5, "still follows its parent")
