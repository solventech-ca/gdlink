extends GutTest

# N15 found while building a 3D creature game: a quick A tap leaned the bug and left it leaning, because the "level" Animate fired
# while the "lean" tween was still running and was dropped. Now a different brick takes over a finite tween.
# Spec: docs/specifications/executors/transform3d_executor.md "One animation per node".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _make_runtime(parent: Node) -> GDLinkRuntimeCompat:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	parent.add_child(runtime)
	return runtime

func _rot_anim(target_z: float, duration: float) -> Dictionary:
	return {"operation": "Animate", "space": "Local", "enable_rot": true, "rot_mode": "Absolute",
		"target_rot": Vector3(0, 0, target_z), "duration": duration}

func _run(runtime: GDLinkRuntimeCompat, brick_type: String, brick_name: String, props: Dictionary) -> void:
	runtime.execute_executor({"name": brick_name, "category": "Executor", "brick_type": brick_type, "properties": props})

func test_3d_other_brick_takes_over_running_tween():
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_run(runtime, "Transform3D", "lean", _rot_anim(30.0, 0.5))
	await wait_seconds(0.05)   # the lean is still tilting
	_run(runtime, "Transform3D", "level", _rot_anim(0.0, 0.1))
	await wait_seconds(0.7)
	assert_almost_eq(host.rotation_degrees.z, 0.0, 0.01, "the level brick takes over and finishes at 0 deg")

func test_3d_same_brick_retrigger_keeps_its_tween():
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_run(runtime, "Transform3D", "move", {"operation": "Animate", "space": "Local", "enable_loc": true, "loc_mode": "Relative",
		"target_loc": Vector3(1, 0, 0), "duration": 0.2})
	runtime._adapter.run_ticks(5)   # the same brick fires again while its tween runs
	await wait_seconds(0.5)
	assert_almost_eq(host.position.x, 1.0, 0.001, "re-triggering the same brick must not restart or stack its tween")

func test_3d_endless_spin_is_not_interrupted():
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_run(runtime, "Transform3D", "spin", {"operation": "Animate", "space": "Local", "enable_rot": true, "rot_mode": "Relative",
		"rot_continuous": true, "target_rot": Vector3(0, 360, 0), "duration": 1.0})
	await wait_seconds(0.1)
	_run(runtime, "Transform3D", "scale_up", {"operation": "Animate", "space": "Local", "enable_scale": true, "scale_mode": "Absolute",
		"target_scale": Vector3(2, 2, 2), "duration": 0.1})
	var y_before := host.rotation.y
	await wait_seconds(0.2)
	assert_ne(host.rotation.y, y_before, "the continuous spin keeps running")
	assert_eq(host.scale, Vector3.ONE, "an endless tween keeps the node (as before N15)")

func test_2d_other_brick_takes_over_running_tween():
	var host := Node2D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_run(runtime, "Transform2D", "lean", {"operation": "Animate", "space": "Local", "enable_rot": true, "rot_mode": "Absolute",
		"target_rot": 30.0, "duration": 0.5})
	await wait_seconds(0.05)
	_run(runtime, "Transform2D", "level", {"operation": "Animate", "space": "Local", "enable_rot": true, "rot_mode": "Absolute",
		"target_rot": 0.0, "duration": 0.1})
	await wait_seconds(0.7)
	assert_almost_eq(host.rotation_degrees, 0.0, 0.01, "the 2D level brick takes over and finishes at 0 deg")
