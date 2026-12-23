extends GutTest

# Motion3D Character: the native post-tick resolver (Motion3DExecutor.resolve_character_physics) must give the
# recorded result every tick in World mode - position, velocity, up_direction, floor contact and jump state.
# Expected traces: tests/fixtures/recorded/motion3d_character/ (see helpers/recorded_trace.gd).
# N10: surface_mode "Gravity Relative" lets a Character walk up a wall.
# Spec: docs/specifications/executors/motion3d_executor.md "Surface-relative Character motion".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const Recorded = preload("res://tests/unit/helpers/recorded_trace.gd")

const EPS := 0.0001

func _box(parent: Node, name: String, size: Vector3, position: Vector3, friction := -1.0) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.name = name
	body.position = position
	if friction >= 0.0:
		body.physics_material_override = PhysicsMaterial.new()
		body.physics_material_override.friction = friction
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = size
	body.add_child(shape)
	parent.add_child(body)
	return body

func _world(with_wall := false, friction := -1.0) -> Array:
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, "Floor", Vector3(20, 0.2, 20), Vector3(0, -0.1, 0), friction)
	if with_wall:
		_box(root, "Wall", Vector3(20, 10, 0.2), Vector3(0, 5, 0.6))
	var host := CharacterBody3D.new()
	host.name = "Host"
	var shape := CollisionShape3D.new()
	shape.shape = SphereShape3D.new()
	shape.shape.radius = 0.2
	shape.position = Vector3(0, 0.2, 0)
	host.add_child(shape)
	root.add_child(host)
	host.position = Vector3(0, 0.5, 0)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [root, host, runtime]

func _motion(props: Dictionary) -> Dictionary:
	return {"name": "motion_parity", "category": "Executor", "brick_type": "Motion3D",
		"properties": {"physics_mode": "Character", "motion_type": "move", "use_local_space": true,
			"vector": Vector3.ZERO, "speed": 0.0}.merged(props, true)}

# One call = one tick: the executor runs, then the post-tick Character resolver.
func _record(script: Array, setup: Callable) -> Array:
	var parts := _world(script[0].get("wall", false), script[0].get("friction", -1.0))
	await get_tree().physics_frame
	setup.call(parts)
	var host: CharacterBody3D = parts[1]
	var runtime: GDLinkRuntimeCompat = parts[2]
	var out := []
	for step in script:
		for i in int(step.get("ticks", 1)):
			runtime.execute_executor(_motion(step.get("props", {})))
			var st = runtime._adapter.runtime._motion_state_3d
			out.append([host.global_position, host.velocity, host.up_direction, host.is_on_floor(), st.jumps_remaining, st.jump_count])
	parts[0].queue_free()
	await get_tree().physics_frame
	return out

func _assert_trace(label: String, script: Array, setup := func(_p): pass) -> void:
	var native: Array = await _record(script, setup)
	if Recorded.save("motion3d_character", label, native):
		return
	var expected: Array = Recorded.load_trace("motion3d_character", label)
	assert_gt(expected.size(), 0, label + ": recorded trace present")
	assert_eq(native.size(), expected.size(), label + ": tick count")
	var first_bad := -1
	for i in expected.size():
		var g: Array = expected[i]
		var n: Array = native[i]
		var same: bool = g[0].distance_to(n[0]) < EPS and g[1].distance_to(n[1]) < EPS and g[2].distance_to(n[2]) < EPS \
			and g[3] == n[3] and g[4] == n[4] and g[5] == n[5]
		if not same:
			first_bad = i
			gut.p("%s tick %d expected=%s native=%s" % [label, i, str(g), str(n)])
			break
	assert_eq(first_bad, -1, label + ": native resolver matches the recorded trace every tick")

func _gravity(host: Node, state: Dictionary) -> void:
	host.set_meta("_gravity_state", {"active": true}.merged(state, true))

func test_fall_land_walk_stop():
	await _assert_trace("default gravity", [
		{"ticks": 40},
		{"ticks": 30, "props": {"vector": Vector3(0, 0, 1), "speed": 2.0}},
		{"ticks": 30},
	])

func test_jump():
	await _assert_trace("jump", [
		{"ticks": 30},
		{"ticks": 1, "props": {"character_jump": true, "jump_force": 4.0}},
		{"ticks": 60, "props": {"vector": Vector3(1, 0, 1), "speed": 1.5}},
	])

func test_directional_gravity_with_fall_multiplier():
	await _assert_trace("directional", [{"ticks": 60}], func(p): _gravity(p[1], {"mode": "Directional",
		"vector": Vector3(0, -1, 0), "strength": 9.8, "fall_multiplier": 2.0}))

func test_point_gravity():
	await _assert_trace("point", [{"ticks": 60}], func(p):
		var core := Node3D.new()
		core.name = "Core"
		p[0].add_child(core)
		core.position = Vector3(0, -3, 0)
		_gravity(p[1], {"mode": "Point", "target_node": core, "strength": 9.8, "falloff": 50.0}))

func test_friction_material():
	await _assert_trace("friction", [
		{"ticks": 30, "friction": 0.2},
		{"ticks": 20, "props": {"vector": Vector3(0, 0, 1), "speed": 3.0}},
		{"ticks": 40},
	])

func test_gravity_relative_switches_up_while_grounded():
	var parts := _world(true)
	await get_tree().physics_frame
	var host: CharacterBody3D = parts[1]
	var runtime: GDLinkRuntimeCompat = parts[2]
	for i in 30:
		runtime.execute_executor(_motion({"surface_mode": "Gravity Relative"}))
	assert_true(host.is_on_floor(), "standing on the floor first")
	_gravity(host, {"mode": "Directional", "vector": Vector3(0, 0, 1), "strength": 9.8})
	runtime.execute_executor(_motion({"surface_mode": "Gravity Relative"}))
	assert_almost_eq(host.up_direction.distance_to(Vector3(0, 0, -1)), 0.0, EPS, "up follows the wall gravity on the same tick, grounded")

func test_gravity_relative_climbs_a_wall():
	var parts := _world(true)
	await get_tree().physics_frame
	var host: CharacterBody3D = parts[1]
	var runtime: GDLinkRuntimeCompat = parts[2]
	var walk := {"surface_mode": "Gravity Relative", "align_time": 0.1, "vector": Vector3(0, 0, 1), "speed": 1.0}
	for i in 30:
		runtime.execute_executor(_motion({"surface_mode": "Gravity Relative"}))
	for i in 20:   # walk to the wall (front face at z = 0.5)
		runtime.execute_executor(_motion(walk))
	_gravity(host, {"mode": "Directional", "vector": Vector3(0, 0, 1), "strength": 9.8})
	var y_at := {}
	for i in 240:
		runtime.execute_executor(_motion(walk))
		y_at[i] = host.global_position.y
	var step: float = runtime._adapter.runtime._tick_delta   # each tick moves for the whole tick (2.0.1)
	assert_gt(y_at[239], 1.5, "forward climbs the wall once gravity points into it")
	assert_almost_eq(host.velocity.dot(Vector3.UP), 1.0, 0.001, "walking speed (1 m/s) goes straight up the wall")
	assert_almost_eq(y_at[239] - y_at[179], 60 * step * 1.0, 0.01, "steady climb at the walk speed")
	assert_almost_eq(host.global_transform.basis.y.normalized().dot(Vector3(0, 0, -1)), 1.0, 0.01, "the body aligns its +Y to the wall")
	assert_lt(absf(host.velocity.dot(host.up_direction)), 0.5, "no drift away from the wall while walking on it")

func test_world_mode_is_default():
	var parts := _world(true)
	await get_tree().physics_frame
	var host: CharacterBody3D = parts[1]
	var runtime: GDLinkRuntimeCompat = parts[2]
	for i in 30:
		runtime.execute_executor(_motion({}))
	_gravity(host, {"mode": "Directional", "vector": Vector3(0, 0, 1), "strength": 9.8})
	for i in 60:
		runtime.execute_executor(_motion({"vector": Vector3(0, 0, 1), "speed": 1.0}))
	assert_lt(host.global_position.y, 0.6, "World mode (default) cannot walk up a wall - unchanged behaviour")
