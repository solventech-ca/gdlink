extends GutTest

# Motion2D Character: the native post-tick resolver (Motion2DExecutor.resolve_character_physics) must give the
# recorded result every tick - position, velocity, up_direction, floor contact and jump state - for falling,
# landing, walking, jumping, adding movement, top-down floating, and directional / point / zero gravity.
# Expected traces: tests/fixtures/recorded/motion2d_character/ (see helpers/recorded_trace.gd for where they came
# from and how to re-record after a deliberate change).

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const Recorded = preload("res://tests/unit/helpers/recorded_trace.gd")

const EPS := 0.001  # pixels

func _box(parent: Node, name: String, size: Vector2, position: Vector2, friction := -1.0) -> StaticBody2D:
	var body := StaticBody2D.new()
	body.name = name
	body.position = position
	if friction >= 0.0:
		body.physics_material_override = PhysicsMaterial.new()
		body.physics_material_override.friction = friction
	var shape := CollisionShape2D.new()
	shape.shape = RectangleShape2D.new()
	shape.shape.size = size
	body.add_child(shape)
	parent.add_child(body)
	return body

func _world(friction := -1.0, floating := false) -> Array:
	var root := Node2D.new()
	add_child_autofree(root)
	_box(root, "Floor", Vector2(4000, 20), Vector2(0, 10), friction)
	var host := CharacterBody2D.new()
	host.name = "Host"
	if floating:
		host.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	shape.shape.radius = 8.0
	host.add_child(shape)
	root.add_child(host)
	host.position = Vector2(0, -40)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [root, host, runtime]

func _motion(props: Dictionary) -> Dictionary:
	return {"name": "motion2d_parity", "category": "Executor", "brick_type": "Motion2D",
		"properties": {"physics_mode": "Character", "motion_type": "move", "use_local_space": false,
			"vector": Vector3.ZERO, "speed": 0.0}.merged(props, true)}

# One call = one tick: the executor runs, then the post-tick resolvers.
func _record(script: Array, setup: Callable) -> Array:
	var parts := _world(script[0].get("friction", -1.0), script[0].get("floating", false))
	await get_tree().physics_frame
	setup.call(parts)
	var host: CharacterBody2D = parts[1]
	var runtime: GDLinkRuntimeCompat = parts[2]
	var out := []
	for step in script:
		for i in int(step.get("ticks", 1)):
			runtime.execute_executor(_motion(step.get("props", {})))
			var st = runtime._adapter.runtime._motion_state_2d
			out.append([host.global_position, host.velocity, host.up_direction, host.is_on_floor(), st.jumps_remaining, st.jump_count])
	parts[0].queue_free()
	await get_tree().physics_frame
	return out

func _assert_trace(label: String, script: Array, setup := func(_p): pass) -> void:
	var native: Array = await _record(script, setup)
	if Recorded.save("motion2d_character", label, native):
		return
	var expected: Array = Recorded.load_trace("motion2d_character", label)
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
	assert_eq(first_bad, -1, label + ": native 2D resolver matches the recorded trace every tick")
	var moved := false
	for i in expected.size():
		if expected[i][0].distance_to(expected[0][0]) > 1.0:
			moved = true
	assert_true(moved, label + ": the scenario actually moves the host")

func _gravity(host: Node, state: Dictionary) -> void:
	host.set_meta("_gravity_state", {"active": true}.merged(state, true))

func test_fall_land_walk_stop():
	await _assert_trace("default gravity", [
		{"ticks": 40},
		{"ticks": 30, "props": {"vector": Vector3(1, 0, 0), "speed": 120.0}},
		{"ticks": 30},
	])

func test_jump_and_double_jump():
	await _assert_trace("jump", [
		{"ticks": 40},
		{"ticks": 1, "props": {"character_jump": true, "jump_force": 300.0, "max_jumps": 2}},
		{"ticks": 10, "props": {"vector": Vector3(1, 0, 0), "speed": 80.0}},
		{"ticks": 1, "props": {"character_jump": true, "jump_force": 300.0, "max_jumps": 2}},
		{"ticks": 60, "props": {"vector": Vector3(-1, 0, 0), "speed": 80.0}},
	])

func test_add_movement():
	await _assert_trace("character_add", [
		{"ticks": 30},
		{"ticks": 30, "props": {"vector": Vector3(1, 0, 0), "speed": 100.0, "character_add": true}},
		{"ticks": 20},
	])

func test_top_down_floating():
	await _assert_trace("top-down", [
		{"ticks": 5, "floating": true},
		{"ticks": 30, "props": {"motion_type": "Top-Down", "vector": Vector3(1, -1, 0), "speed": 90.0}},
		{"ticks": 20},
	])

func test_directional_gravity_with_fall_multiplier():
	await _assert_trace("directional", [{"ticks": 60}], func(p): _gravity(p[1], {"mode": "Directional",
		"vector": Vector3(0, 1, 0), "strength": 600.0, "fall_multiplier": 2.0}))

func test_sideways_directional_gravity():
	await _assert_trace("sideways", [{"ticks": 40}], func(p): _gravity(p[1], {"mode": "Directional",
		"vector": Vector3(1, 0, 0), "strength": 500.0}))

func test_point_gravity():
	await _assert_trace("point", [{"ticks": 60}], func(p):
		var core := Node2D.new()
		core.name = "Core"
		p[0].add_child(core)
		core.position = Vector2(200, -40)
		_gravity(p[1], {"mode": "Point", "target_node": core, "strength": 500.0, "falloff": 1000.0}))

func test_zero_gravity_mode():
	await _assert_trace("zero", [
		{"ticks": 10, "props": {"vector": Vector3(1, 0, 0), "speed": 100.0}},
		{"ticks": 20},
	], func(p): _gravity(p[1], {"mode": "Zero"}))

func test_friction_material():
	await _assert_trace("friction", [
		{"ticks": 30, "friction": 0.2},
		{"ticks": 20, "props": {"vector": Vector3(1, 0, 0), "speed": 200.0}},
		{"ticks": 40},
	])
