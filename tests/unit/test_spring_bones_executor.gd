extends GutTest

# Spring Bones executor (companion brick to DynaBones). A two-chain skeleton with a
# SpringBoneSimulator3D is built in code. Spec: docs/specifications/executors/spring_bones_executor.md.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

# Returns [host, simulator, runtime].
func _creature() -> Array:
	var host := Node3D.new()
	host.name = "Critter"
	add_child_autofree(host)
	var sk := Skeleton3D.new()
	host.add_child(sk)
	var body := sk.add_bone("Body")
	for side in ["L", "R"]:
		var parent := body
		for j in 3:
			var b := sk.add_bone("Antenna%s%d" % [side, j])
			sk.set_bone_parent(b, parent)
			sk.set_bone_rest(b, Transform3D(Basis(), Vector3(0.05 if side == "L" else -0.05, 0.08, 0.02) if j == 0 else Vector3(0, 0.06, 0)))
			parent = b
	sk.reset_bone_poses()
	var sim := SpringBoneSimulator3D.new()
	sk.add_child(sim)
	sim.set_setting_count(2)
	for i in 2:
		var side := "L" if i == 0 else "R"
		sim.set_root_bone_name(i, "Antenna%s0" % side)
		sim.set_end_bone_name(i, "Antenna%s2" % side)
		sim.set_stiffness(i, 1.0)
		sim.set_drag(i, 0.4)
		sim.set_radius(i, 0.02)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [host, sim, runtime]

func _run(runtime: GDLinkRuntimeCompat, props: Dictionary, brick_name := "spring") -> void:
	runtime.execute_executor({"name": brick_name, "category": "Executor", "brick_type": "Spring Bones", "properties": props})

func test_set_params_writes_only_toggled_values():
	var c := _creature()
	var sim: SpringBoneSimulator3D = c[1]
	_run(c[2], {"operation": "Set Params", "setting": 1, "stiffness": 2.5, "drag": 0.7, "apply_stiffness": true, "apply_drag": false,
		"apply_radius": false, "radius": 0.2})
	assert_almost_eq(sim.get_stiffness(1), 2.5, 0.001, "toggled stiffness written to chain 1")
	assert_almost_eq(sim.get_drag(1), 0.4, 0.001, "drag left alone (not toggled)")
	assert_almost_eq(sim.get_radius(1), 0.02, 0.001, "radius left alone (not toggled)")
	assert_almost_eq(sim.get_stiffness(0), 1.0, 0.001, "chain 0 untouched")
	_run(c[2], {"operation": "Set Params", "setting": -1, "stiffness": 0.3, "drag": 0.9, "apply_stiffness": true, "apply_drag": true}, "all")
	for i in 2:
		assert_almost_eq(sim.get_stiffness(i), 0.3, 0.001, "setting -1 = every chain")
		assert_almost_eq(sim.get_drag(i), 0.9, 0.001)

func test_gravity_from_body_follows_character_up():
	var host := CharacterBody3D.new()
	add_child_autofree(host)
	var c := _creature()
	var sk: Skeleton3D = c[1].get_parent()
	sk.reparent(host)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	host.up_direction = Vector3(0, 0, -1)   # walking on a wall
	_run(runtime, {"operation": "Set Params", "gravity": 0.5, "gravity_from_body": true, "apply_stiffness": false, "apply_drag": false})
	assert_almost_eq((c[1] as SpringBoneSimulator3D).get_gravity_direction(0).distance_to(Vector3(0, 0, 1)), 0.0, 0.001,
		"dangling parts hang toward the body's gravity")

func test_impulse_restores_the_inspector_force():
	var c := _creature()
	var sim: SpringBoneSimulator3D = c[1]
	sim.external_force = Vector3(0, 0.1, 0)
	_run(c[2], {"operation": "Impulse", "impulse": Vector3(0, 0, -2), "impulse_space": "World", "impulse_time": 0.1})
	assert_almost_eq(sim.external_force.distance_to(Vector3(0, 0.1, -2)), 0.0, 0.001, "impulse added to the inspector force")
	await wait_seconds(0.25)
	assert_almost_eq(sim.external_force.distance_to(Vector3(0, 0.1, 0)), 0.0, 0.001, "back to the inspector force after impulse_time")

func test_wind_gusts_while_held_then_stops():
	var c := _creature()
	var sim: SpringBoneSimulator3D = c[1]
	for f in 10:
		_run(c[2], {"operation": "Wind", "wind": Vector3(1, 0, 0), "gust": 0.5, "gust_rate": 1.0})
		await get_tree().physics_frame
	assert_gt(sim.external_force.x, 0.4, "wind blows while the brick fires")
	await wait_seconds(0.35)
	assert_almost_eq(sim.external_force.length(), 0.0, 0.001, "released: back to the inspector force")

func test_enable_disable_reset_and_missing():
	var c := _creature()
	var sim: SpringBoneSimulator3D = c[1]
	_run(c[2], {"operation": "Disable"})
	assert_false(sim.active, "Disable turns the simulator off")
	_run(c[2], {"operation": "Enable"}, "on")
	assert_true(sim.active)
	_run(c[2], {"operation": "Reset"}, "reset")   # must not error
	var lone := Node3D.new()
	add_child_autofree(lone)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	lone.add_child(rt)
	_run(rt, {"operation": "Set Params"}, "lonely")
	var found := 0
	for err in get_errors():
		if str(err.code).contains("Spring Bones") or str(err.rationale).contains("Spring Bones"):
			found += 1
			err.handled = true
	assert_eq(found, 1, "one warning (debug builds) without a simulator")
