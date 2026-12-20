extends GutTest

# Simple Move (Motion2D / Motion3D, physics_mode Simple): the native post-tick apply (resolve_simple_moves) must give
# the recorded result every tick - global and local space, the diagonal factor, rotated hosts, and an
# AnimatableBody's constant_linear_velocity (host and AnimatableBody children).
# Expected traces: tests/fixtures/recorded/simple_move/ (see helpers/recorded_trace.gd).

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const Recorded = preload("res://tests/unit/helpers/recorded_trace.gd")

const EPS := 0.0001

func _host(dim: String, kind: String) -> Array:
	var host: Node
	if dim == "2D":
		host = AnimatableBody2D.new() if kind == "animatable" else Node2D.new()
		host.rotation = 0.5
	else:
		host = AnimatableBody3D.new() if kind == "animatable" else Node3D.new()
		host.rotation = Vector3(0.2, 0.7, 0.1)
	host.name = "Host"
	if kind == "animatable":
		var child: Node = AnimatableBody2D.new() if dim == "2D" else AnimatableBody3D.new()
		child.name = "Rider"
		host.add_child(child)
	add_child_autofree(host)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [host, runtime]

func _motion(dim: String, props: Dictionary) -> Dictionary:
	return {"name": "simple_parity", "category": "Executor", "brick_type": "Motion" + dim,
		"properties": {"physics_mode": "Simple", "motion_type": "move"}.merged(props, true)}

func _snapshot(host: Node) -> Array:
	var out := [host.global_position]
	if host.has_method("get_constant_linear_velocity"):
		out.append(host.constant_linear_velocity)
		out.append(host.get_node("Rider").constant_linear_velocity)
	return out

func _record(dim: String, kind: String, script: Array) -> Array:
	var parts := _host(dim, kind)
	await get_tree().physics_frame
	var out := []
	for step in script:
		for i in int(step.get("ticks", 1)):
			parts[1].execute_executor(_motion(dim, step.get("props", {})))
			out.append(_snapshot(parts[0]))
	parts[0].queue_free()
	await get_tree().process_frame
	return out

func _close(a, b) -> bool:
	if a is Vector2 or a is Vector3:
		return a.distance_to(b) < EPS
	return a == b

func _assert_trace(label: String, dim: String, kind: String, script: Array) -> void:
	var native: Array = await _record(dim, kind, script)
	if Recorded.save("simple_move", label, native):
		return
	var expected: Array = Recorded.load_trace("simple_move", label)
	assert_gt(expected.size(), 0, label + ": recorded trace present")
	assert_eq(native.size(), expected.size(), label + ": tick count")
	var first_bad := -1
	for i in expected.size():
		var same: bool = expected[i].size() == native[i].size()
		for j in expected[i].size():
			same = same and _close(expected[i][j], native[i][j])
		if not same:
			first_bad = i
			gut.p("%s tick %d expected=%s native=%s" % [label, i, str(expected[i]), str(native[i])])
			break
	assert_eq(first_bad, -1, label + ": native Simple Move apply matches the recorded trace every tick")
	# A plain node moves at once; an AnimatableBody (sync_to_physics) only after a physics step, which these ticks do
	# not wait for, so for it the proof is its constant_linear_velocity.
	var moved: bool = expected[-1][0].distance_to(expected[0][0]) > 0.01
	for snap in expected:
		if snap.size() > 1 and snap[1].length() > 0.01:
			moved = true
	assert_true(moved, label + ": the scenario actually moves the host")

func _cases(dim: String) -> Array:
	var diag := Vector3(1, 1, 0) if dim == "2D" else Vector3(1, 0, 1)
	var speed := 120.0 if dim == "2D" else 2.0
	return [
		["global", [{"ticks": 20, "props": {"use_local_space": false, "vector": Vector3(1, 0, 0), "speed": speed}}]],
		["local", [{"ticks": 20, "props": {"use_local_space": true, "vector": Vector3(1, 0, 0), "speed": speed}}]],
		["diagonal factor", [{"ticks": 20, "props": {"use_local_space": false, "vector": diag, "speed": speed,
			"normalize_diagonal_speed": true, "diagonal_speed_factor": 0.7}}]],
		["local diagonal, then stop", [
			{"ticks": 15, "props": {"use_local_space": true, "vector": diag, "speed": speed, "diagonal_speed_factor": 0.5}},
			{"ticks": 5, "props": {"vector": Vector3.ZERO}}]],
	]

func test_simple_move_2d():
	for kind in ["node", "animatable"]:
		for c in _cases("2D"):
			await _assert_trace("2D %s %s" % [kind, c[0]], "2D", kind, c[1])

func test_simple_move_3d():
	for kind in ["node", "animatable"]:
		for c in _cases("3D"):
			await _assert_trace("3D %s %s" % [kind, c[0]], "3D", kind, c[1])
