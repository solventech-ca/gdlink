extends GutTest

# SpringArm3D On Ground "Tilt Up" + Tilt Up Limit (when the camera hits the ground behind the
# player it looks up further, to a limit such as 75 degrees). A 2.4 m arm on a pivot
# 0.5 m above a floor is pitched far down (its full-length end would be 2 m under the floor): the camera rests on the
# floor at full length and the view looks up until Tilt Up Limit above the horizon - never further.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _view_up(limit) -> float:
	var root := Node3D.new()
	add_child_autofree(root)
	var floor_body := StaticBody3D.new()
	root.add_child(floor_body)
	var floor_shape := CollisionShape3D.new()
	floor_shape.shape = BoxShape3D.new()
	floor_shape.shape.size = Vector3(20, 0.2, 20)
	floor_shape.position = Vector3(0, -0.1, 0)
	floor_body.add_child(floor_shape)
	var pitch := Node3D.new()
	pitch.position = Vector3(0, 0.5, 0)
	pitch.rotation_degrees = Vector3(85, 0, 0)   # the arm's +Z (toward its end) points steeply down
	root.add_child(pitch)
	var arm := SpringArm3D.new()
	arm.spring_length = 2.4
	pitch.add_child(arm)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	arm.add_child(rt)
	var props := {"spring_length": 2.4, "enable_smoothing": true, "smoothing_mode": "Rotation", "smoothing_speed": 0.0,
		"on_ground": "Tilt Up", "margin": 0.05}
	if limit != null: props["tilt_up_limit"] = limit
	for f in 6:
		rt.execute_executor({"name": "arm", "category": "Executor", "brick_type": "SpringArm3D", "properties": props})
		await get_tree().physics_frame
	return rad_to_deg(asin(clampf(-arm.global_basis.z.y, -1.0, 1.0)))   # the camera looks along the arm's -Z

func test_the_view_looks_up_to_the_limit_and_no_further():
	var by_default := await _view_up(null)
	var at_75 := await _view_up(75.0)
	gut.p("arm pitched under the floor: view %.1f deg above the horizon by default (12), %.1f deg with Tilt Up Limit 75" % [by_default, at_75])
	assert_almost_eq(by_default, 12.0, 1.0, "default: up to 12 deg above the horizon")
	assert_almost_eq(at_75, 75.0, 1.0, "Tilt Up Limit 75: up to 75 deg, never past it")
