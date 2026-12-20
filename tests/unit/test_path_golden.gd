extends "res://addons/gut/test.gd"
## Path executor behaviour lock: the host's global transform (heading, tilt, scale), progress, direction and platform
## velocity after a fixed number of ticks, for 2D and 3D, on rotated and offset paths, in both travel directions.
## Compared with res://tests/fixtures/path_golden.json, recorded from the Path executor before its 2D/3D halves were
## shared. This records what Path does today, including known defects (Start/Stop under Always Run, tilt adding up
## each tick, local tangents used as global): a fix for one of them changes its golden on purpose, in its own commit.
## Re-record: run the unit suite with GDLINK_WRITE_PATH_GOLDEN=1.

const GOLDEN_PATH := "res://tests/fixtures/path_golden.json"
const SAMPLE_TICKS := [1, 15, 45, 90, 150]
const TOLERANCE := 0.0001


func _path_3d() -> Path3D:
	var path := Path3D.new()
	path.name = "GoldenPath3D"
	path.position = Vector3(3, 1, -2)
	path.rotation = Vector3(0.0, 0.7, 0.3)
	var curve := Curve3D.new()
	for p in [Vector3(0, 0, 0), Vector3(4, 0, 0), Vector3(4, 2, 4), Vector3(0, 1, 6)]:
		curve.add_point(p)
	path.curve = curve
	return path


func _path_2d() -> Path2D:
	var path := Path2D.new()
	path.name = "GoldenPath2D"
	path.position = Vector2(50, 20)
	path.rotation = 0.5
	var curve := Curve2D.new()
	for p in [Vector2(0, 0), Vector2(100, 0), Vector2(100, 80), Vector2(0, 120)]:
		curve.add_point(p)
	path.curve = curve
	return path


func _brick(props: Dictionary) -> Node:
	var brick: Node = ClassDB.instantiate("PathExecutor")
	for key in props:
		brick.set_property(key, props[key])
	return brick


func _flatten(host: Node) -> Array:
	var out: Array = []
	if host is Node3D:
		var t: Transform3D = host.global_transform
		for col in [t.basis.x, t.basis.y, t.basis.z, t.origin]:
			out.append_array([col.x, col.y, col.z])
	else:
		var t2: Transform2D = host.global_transform
		for col in [t2.x, t2.y, t2.origin]:
			out.append_array([col.x, col.y])
	out.append(float(host.get_meta("gdlink_path_progress", -1.0)))
	out.append(float(host.get_meta("gdlink_path_dir", 0.0)))
	var vel = host.get_meta("gdlink_path_linear_velocity") if host.has_meta("gdlink_path_linear_velocity") else null  # cleared while stopped
	if vel is Vector3:
		out.append_array([vel.x, vel.y, vel.z])
	elif vel is Vector2:
		out.append_array([vel.x, vel.y])
	return out


## One case: a host (Node3D/Node2D or AnimatableBody) on a path, the main brick every tick, and optional extra bricks
## run once at a given tick ({tick: props}). Returns {tick: flattened state}.
func _run_case(three_d: bool, host_kind: String, host_scale: float, main_props: Dictionary, extra: Dictionary = {}, sample_ticks: Array = SAMPLE_TICKS) -> Dictionary:
	var path: Node = _path_3d() if three_d else _path_2d()
	add_child_autofree(path)
	var host: Node
	if three_d:
		host = AnimatableBody3D.new() if host_kind == "body" else Node3D.new()
		host.scale = Vector3.ONE * host_scale
	else:
		host = AnimatableBody2D.new() if host_kind == "body" else Node2D.new()
		host.scale = Vector2.ONE * host_scale
	add_child_autofree(host)
	var runtime := Node.new()
	host.add_child(runtime)
	var props := main_props.duplicate()
	props["path_node"] = str(path.get_path())
	var main := _brick(props)
	add_child_autofree(main)
	var extras := {}
	for tick in extra:
		var p: Dictionary = extra[tick].duplicate()
		p["path_node"] = str(path.get_path())
		extras[tick] = _brick(p)
		add_child_autofree(extras[tick])
	var samples := {}
	for tick in range(1, sample_ticks.max() + 1):
		if extras.has(tick):
			extras[tick].execute(runtime)
		main.execute(runtime)
		if tick in sample_ticks:
			samples[str(tick)] = _flatten(host)
	return samples


func _cases() -> Dictionary:
	var c := {}
	c["3d_loop_orient_local"] = _run_case(true, "node", 1.0, {"movement_speed": 3.0, "loop_mode": "Loop", "auto_orient": true, "orient_speed": 10.0})
	c["3d_orient_instant_global_scaled"] = _run_case(true, "node", 2.0, {"movement_speed": 4.0, "auto_orient": true, "orient_speed": 0.0, "orient_space": "Global", "orient_axis": "-X (Left)"})
	c["3d_orient_axes"] = _run_case(true, "node", 1.0, {"movement_speed": 4.0, "auto_orient": true, "orient_speed": 0.0, "orient_axis": "+Y (Up)"})
	c["3d_tilt_no_orient"] = _run_case(true, "node", 1.0, {"movement_speed": 3.0, "tilt": 20.0})
	c["3d_tilt_with_orient"] = _run_case(true, "node", 1.5, {"movement_speed": 3.0, "tilt": -15.0, "auto_orient": true, "orient_speed": 0.0})
	c["3d_pingpong_reverse_body"] = _run_case(true, "body", 1.0, {"movement_speed": 8.0, "loop_mode": "Ping-Pong", "auto_orient": true, "orient_speed": 6.0})
	c["3d_once_negative_speed"] = _run_case(true, "node", 1.0, {"movement_speed": -5.0, "loop_mode": "Once"})
	c["3d_absolute"] = _run_case(true, "node", 1.0, {"position_mode": "Absolute", "progress": 0.4, "auto_orient": true, "orient_speed": 0.0})
	c["3d_snap_ease"] = _run_case(true, "node", 1.0, {"follow_mode": "Snap to Points", "target_point": 2, "snap_ease": "Ease In-Out", "movement_speed": 5.0})
	c["3d_snap_negative_speed"] = _run_case(true, "node", 1.0, {"follow_mode": "Snap to Points", "target_point": 1, "movement_speed": -3.0})
	c["3d_toggle_stop_start"] = _run_case(true, "body", 1.0, {"movement_speed": 4.0},
		{20: {"trigger_action": "Toggle Direction"}, 40: {"trigger_action": "Stop"}, 80: {"trigger_action": "Start"}})
	c["2d_loop_orient_default_axis"] = _run_case(false, "node", 1.0, {"movement_speed": 60.0, "auto_orient": true, "orient_speed": 10.0})
	c["2d_orient_negx_pingpong"] = _run_case(false, "node", 1.0, {"movement_speed": 200.0, "loop_mode": "Ping-Pong", "auto_orient": true, "orient_speed": 5.0, "orient_axis": "-X (Left)"})
	c["2d_orient_y_axes_scaled"] = _run_case(false, "node", 2.0, {"movement_speed": 90.0, "auto_orient": true, "orient_speed": 0.0, "orient_axis": "+Y (Up)"})
	c["2d_tilt_no_orient"] = _run_case(false, "node", 1.0, {"movement_speed": 60.0, "tilt": 10.0})
	c["2d_once_body"] = _run_case(false, "body", 1.0, {"movement_speed": 150.0, "loop_mode": "Once"})
	c["2d_snap_negative_speed"] = _run_case(false, "node", 1.0, {"follow_mode": "Snap to Points", "target_point": 3, "movement_speed": -2.0, "snap_ease": "Ease Out"})
	c["2d_toggle_stop_start"] = _run_case(false, "body", 1.0, {"movement_speed": 80.0},
		{20: {"trigger_action": "Toggle Direction"}, 40: {"trigger_action": "Stop"}, 80: {"trigger_action": "Start"}})
	return c


func test_path_matches_golden():
	var cases := _cases()
	if OS.get_environment("GDLINK_WRITE_PATH_GOLDEN") == "1":
		var f := FileAccess.open(GOLDEN_PATH, FileAccess.WRITE)
		f.store_string(JSON.stringify(cases, "\t"))
		f.close()
		pass_test("golden written: %d cases" % cases.size())
		return
	var f := FileAccess.open(GOLDEN_PATH, FileAccess.READ)
	assert_not_null(f, "missing " + GOLDEN_PATH)
	if f == null:
		return
	var golden: Dictionary = JSON.parse_string(f.get_as_text())
	assert_eq(cases.keys().size(), golden.keys().size(), "case count")
	for name in golden:
		assert_true(cases.has(name), "case %s ran" % name)
		if not cases.has(name):
			continue
		for tick in golden[name]:
			var want: Array = golden[name][tick]
			var got: Array = cases[name].get(tick, [])
			assert_eq(got.size(), want.size(), "%s tick %s: value count" % [name, tick])
			var worst := 0.0
			for i in mini(got.size(), want.size()):
				worst = maxf(worst, absf(float(got[i]) - float(want[i])))
			assert_true(worst <= TOLERANCE, "%s tick %s: off by %f" % [name, tick, worst])


## The host's global position in a flattened sample (2D or 3D).
func _position(sample: Array, three_d: bool) -> Array:
	return sample.slice(9, 12) if three_d else sample.slice(4, 6)


func test_stop_pauses_always_run_and_start_resumes_it():
	for three_d in [true, false]:
		var speed := 4.0 if three_d else 80.0
		var s := _run_case(three_d, "node", 1.0, {"movement_speed": speed},
			{40: {"trigger_action": "Stop"}, 80: {"trigger_action": "Start"}}, [38, 39, 41, 79, 85])
		var dim := "3D" if three_d else "2D"
		assert_ne(_position(s["38"], three_d), _position(s["39"], three_d), "%s: Always Run moves before Stop" % dim)
		assert_eq(_position(s["41"], three_d), _position(s["79"], three_d), "%s: Stop pauses Always Run" % dim)
		assert_ne(_position(s["79"], three_d), _position(s["85"], three_d), "%s: Start resumes it" % dim)



## The host's facing direction (local -Z in 3D, local +X in 2D) in a flattened sample.
func _facing(sample: Array, three_d: bool) -> Vector3:
	if three_d:
		return -Vector3(sample[6], sample[7], sample[8]).normalized()
	return Vector3(sample[0], sample[1], 0.0).normalized()


func test_auto_orient_faces_the_world_direction_of_travel_on_a_rotated_path():
	# Golden paths are rotated and offset: the heading must follow the path's world tangent, both ways along it.
	for three_d in [true, false]:
		var axis := "-Z (Back)" if three_d else "+X (Right)"
		for speed in ([3.0, -3.0] if three_d else [60.0, -60.0]):
			var s := _run_case(three_d, "node", 1.0, {"movement_speed": speed, "loop_mode": "Loop", "auto_orient": true,
				"orient_speed": 0.0, "orient_axis": axis, "progress": 0.0}, {}, [30, 31])
			var a: Array = _position(s["30"], three_d)
			var b: Array = _position(s["31"], three_d)
			var moved := (Vector3(b[0], b[1], b[2]) - Vector3(a[0], a[1], a[2])) if three_d else (Vector3(b[0], b[1], 0) - Vector3(a[0], a[1], 0))
			var dot := _facing(s["31"], three_d).dot(moved.normalized())
			assert_gt(dot, 0.95, "%s speed %.0f: the host faces where it is going (dot %.3f)" % ["3D" if three_d else "2D", speed, dot])


func test_2d_auto_orient_keeps_its_heading_at_the_end_of_the_path():
	# At the last unit of the path the tangent is taken looking back; it must not turn the host around.
	var s := _run_case(false, "node", 1.0, {"movement_speed": 400.0, "loop_mode": "Once", "auto_orient": true,
		"orient_speed": 0.0}, {}, [200])
	var at_end := _facing(s["200"], false)
	var p: Path2D = null
	for child in get_children():
		if child is Path2D:
			p = child
	var last_leg: Vector2 = p.global_transform.basis_xform(p.curve.get_point_position(3) - p.curve.get_point_position(2)).normalized()
	assert_gt(at_end.dot(Vector3(last_leg.x, last_leg.y, 0)), 0.95, "at the end the host still faces along the last leg")



func test_3d_auto_orient_keeps_the_hosts_scale():
	for orient_speed in [0.0, 6.0]:
		var s := _run_case(true, "node", 2.0, {"movement_speed": 4.0, "auto_orient": true, "orient_speed": orient_speed}, {}, [10, 60])
		for tick in ["10", "60"]:
			var b := Basis(Vector3(s[tick][0], s[tick][1], s[tick][2]), Vector3(s[tick][3], s[tick][4], s[tick][5]),
				Vector3(s[tick][6], s[tick][7], s[tick][8]))
			assert_almost_eq(b.get_scale(), Vector3.ONE * 2.0, Vector3.ONE * 0.0001,
				"Orient Spd %.0f tick %s: a host scaled x2 stays x2" % [orient_speed, tick])



func test_tilt_is_a_fixed_bank_not_a_spin():
	# Without Auto Orient the host keeps its own heading; Tilt banks it by a fixed angle, every tick the same.
	var s2 := _run_case(false, "node", 1.0, {"movement_speed": 60.0, "tilt": 10.0}, {}, [5, 50])
	for tick in ["5", "50"]:
		var angle := atan2(float(s2[tick][1]), float(s2[tick][0]))
		assert_almost_eq(angle, deg_to_rad(10.0), 0.0001, "2D tick %s: the host is turned by the Tilt, 10 degrees" % tick)
	var s3 := _run_case(true, "node", 1.0, {"movement_speed": 3.0, "tilt": 20.0}, {}, [5, 50])
	for tick in ["5", "50"]:
		var b := Basis(Vector3(s3[tick][0], s3[tick][1], s3[tick][2]), Vector3(s3[tick][3], s3[tick][4], s3[tick][5]),
			Vector3(s3[tick][6], s3[tick][7], s3[tick][8]))
		var turned := rad_to_deg(Quaternion(b.orthonormalized()).get_angle())
		assert_almost_eq(turned, 20.0, 0.01, "3D tick %s: the host is rolled by the Tilt, 20 degrees" % tick)
	# With Auto Orient and a turn speed the bank must not drift either: the roll around the heading stays the Tilt.
	var so := _run_case(true, "node", 1.0, {"movement_speed": 3.0, "tilt": 20.0, "auto_orient": true, "orient_speed": 0.0,
		"orient_axis": "-Z (Back)"}, {}, [40])
	var bo := Basis(Vector3(so["40"][0], so["40"][1], so["40"][2]), Vector3(so["40"][3], so["40"][4], so["40"][5]),
		Vector3(so["40"][6], so["40"][7], so["40"][8]))
	var forward := -bo.z.normalized()
	var unbanked := Basis.looking_at(forward, _world_up_at(so["40"]))
	assert_true(forward.is_finite(), "a heading was written")
	var roll := rad_to_deg(unbanked.y.signed_angle_to(bo.y.normalized(), forward))
	assert_almost_eq(absf(roll), 20.0, 0.5, "with Auto Orient the bank around the heading is the Tilt (got %.2f)" % roll)


## The path's up at a 3D sample, taken from the golden path (used to rebuild the unbanked heading).
func _world_up_at(_sample: Array) -> Vector3:
	var p: Path3D = null
	for child in get_children():
		if child is Path3D:
			p = child
	var offset := p.curve.get_closest_offset(p.global_transform.affine_inverse() * Vector3(_sample[9], _sample[10], _sample[11]))
	var t := p.curve.sample_baked_with_rotation(offset, true, true)
	return (p.global_transform.basis * t.basis.y).normalized()



func test_snap_to_points_reaches_the_point_with_either_sign_of_speed():
	for speed in [3.0, -3.0]:
		var s := _run_case(true, "node", 1.0, {"follow_mode": "Snap to Points", "target_point": 1, "movement_speed": speed}, {}, [300])
		var p: Path3D = null
		for child in get_children():
			if child is Path3D:
				p = child
		var target := p.global_transform * p.curve.get_point_position(1)
		var at := Vector3(s["300"][9], s["300"][10], s["300"][11])
		assert_almost_eq(at, target, Vector3.ONE * 0.0001, "Speed %.0f: the host arrives at point 1" % speed)
