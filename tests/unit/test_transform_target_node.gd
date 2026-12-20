extends GutTest

# N9 (Transform target node) found while building a 3D creature game: one graph on the body drives a child part.
# Spec: docs/specifications/executors/transform3d_executor.md "Target node".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _make_runtime(parent: Node) -> GDLinkRuntimeCompat:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	parent.add_child(runtime)
	return runtime

func _run(runtime: GDLinkRuntimeCompat, brick_type: String, props: Dictionary, brick_name := "transform_target_test") -> void:
	runtime.execute_executor({"name": brick_name, "category": "Executor", "brick_type": brick_type, "properties": props})

func _count_warnings(needle: String) -> int:
	var warnings := 0
	for err in get_errors():
		if str(err.code).contains(needle) or str(err.rationale).contains(needle):
			warnings += 1
			err.handled = true
	return warnings

func _host_3d() -> Array:
	var host := Node3D.new()
	add_child_autofree(host)
	host.position = Vector3(1, 0, 0)
	var model := Node3D.new()
	model.name = "Model"
	host.add_child(model)
	var head := Node3D.new()
	head.name = "Head"
	model.add_child(head)
	return [host, model, head, _make_runtime(host)]

func test_3d_empty_target_moves_the_host():
	var p := _host_3d()
	_run(p[3], "Transform3D", {"operation": "Set", "space": "Local", "enable_loc": true, "loc_mode": "Absolute", "target_loc": Vector3(0, 2, 0)})
	assert_eq(p[0].position, Vector3(0, 2, 0), "legacy: no target_node changes the host")
	assert_eq(p[1].position, Vector3.ZERO)

func test_3d_child_name_moves_only_the_child():
	var p := _host_3d()
	_run(p[3], "Transform3D", {"target_node": "Model", "operation": "Set", "space": "Local", "enable_loc": true,
		"loc_mode": "Absolute", "target_loc": Vector3(0, -0.06, 0), "enable_rot": true, "rot_mode": "Absolute", "target_rot": Vector3(0, 0, 7)})
	assert_eq(p[0].position, Vector3(1, 0, 0), "the host stays put")
	assert_almost_eq(p[1].position.y, -0.06, 0.0001, "the child moves in its parent's (the host's) space")
	assert_almost_eq(p[1].rotation_degrees.z, 7.0, 0.001)

func test_3d_relative_path_and_nested_name():
	var p := _host_3d()
	_run(p[3], "Transform3D", {"target_node": "Model/Head", "operation": "Set", "space": "Local", "enable_rot": true,
		"rot_mode": "Relative", "target_rot": Vector3(0, 30, 0)})
	assert_almost_eq(p[2].rotation_degrees.y, 30.0, 0.001, "a path below the host resolves")
	_run(p[3], "Transform3D", {"target_node": "Head", "operation": "Set", "space": "Local", "enable_rot": true,
		"rot_mode": "Relative", "target_rot": Vector3(0, 30, 0)}, "nested_name")
	assert_almost_eq(p[2].rotation_degrees.y, 60.0, 0.001, "a bare name finds a grandchild of the host first")
	assert_eq(p[1].rotation, Vector3.ZERO)

func test_3d_global_space_on_child():
	var p := _host_3d()
	_run(p[3], "Transform3D", {"target_node": "Model", "operation": "Set", "space": "Global", "enable_loc": true,
		"loc_mode": "Absolute", "target_loc": Vector3(5, 0, 0)})
	assert_almost_eq(p[1].global_position.x, 5.0, 0.0001)
	assert_almost_eq(p[1].position.x, 4.0, 0.0001, "local offset follows from the host at x=1")

func test_3d_host_and_child_animate_together():
	var p := _host_3d()
	var anim := {"operation": "Animate", "space": "Local", "enable_loc": true, "loc_mode": "Absolute", "duration": 0.05}
	_run(p[3], "Transform3D", anim.merged({"target_loc": Vector3(3, 0, 0)}), "host_tween")
	_run(p[3], "Transform3D", anim.merged({"target_node": "Model", "target_loc": Vector3(0, 1, 0)}), "child_tween")
	await wait_seconds(0.3)
	assert_almost_eq(p[0].position.x, 3.0, 0.001, "the host tween ran")
	assert_almost_eq(p[1].position.y, 1.0, 0.001, "the child tween ran at the same time (guard is per node)")

func test_3d_missing_target_changes_nothing():
	var p := _host_3d()
	_run(p[3], "Transform3D", {"target_node": "NoSuchPart", "operation": "Set", "space": "Local", "enable_loc": true,
		"loc_mode": "Absolute", "target_loc": Vector3(9, 9, 9)})
	p[3]._adapter.run_ticks(3)   # the same brick keeps firing every tick
	assert_eq(_count_warnings("NoSuchPart"), 1, "a missing target warns once per brick (debug builds)")
	assert_eq(p[0].position, Vector3(1, 0, 0), "a missing target must not fall back to moving the host")
	assert_eq(p[1].position, Vector3.ZERO)

func test_2d_child_name_moves_only_the_child():
	var host := Node2D.new()
	add_child_autofree(host)
	var sprite := Node2D.new()
	sprite.name = "Sprite"
	host.add_child(sprite)
	var runtime := _make_runtime(host)
	_run(runtime, "Transform2D", {"target_node": "Sprite", "operation": "Set", "space": "Local", "enable_loc": true,
		"loc_mode": "Absolute", "target_loc": Vector2(10, -4)})
	assert_eq(host.position, Vector2.ZERO, "the 2D host stays put")
	assert_eq(sprite.position, Vector2(10, -4))
	_run(runtime, "Transform2D", {"target_node": "Missing", "operation": "Set", "space": "Local", "enable_loc": true,
		"loc_mode": "Absolute", "target_loc": Vector2(50, 50)}, "missing_2d")
	assert_eq(host.position, Vector2.ZERO, "a missing 2D target changes nothing")
	assert_eq(_count_warnings("'Missing'"), 1, "a missing 2D target warns once")
