extends "res://addons/gut/test.gd"

var LogicBrickRuntime = load("res://tests/unit/helpers/runtime_compat.gd")

func test_listener_smoke_tests():
	var runtime = LogicBrickRuntime.new()
	add_child(runtime)
	
	# Smoke tests to ensure evaluate_listener doesn't crash for various types
	
	# 1. ALWAYS Listener
	var listener_always = {
		"name": "listener_always",
		"type": "Listener",
		"brick_type": "Always",
		"properties": {}
	}
	var result_always = runtime.evaluate_listener(listener_always)
	assert_true(result_always, "Always listener should return true on first frame")
	
	# 2. DELAY Listener
	var listener_delay = {
		"name": "listener_delay",
		"type": "Listener",
		"brick_type": "Delay",
		"properties": { "delay": 0, "duration": 1 }
	}
	# Delay 0 should trigger immediately? 
	# Evaluate delay listener logic: if ticks < delay: off.
	# ticks starts at 0. So 0 < 0 is false.
	# So it goes to duration check.
	var result_delay = runtime.evaluate_listener(listener_delay)
	# Delay 0 / Duration 1: the listener is on for the first tick.
	assert_true(result_delay, "Delay 0, Duration 1 is on in the first tick")
	
	# 3. RANDOM Listener
	var listener_random = {
		"name": "listener_random",
		"type": "Listener",
		"brick_type": "Random",
		"properties": { "chance": 100.0 } # 100% chance
	}
	var result_random = runtime.evaluate_listener(listener_random)
	assert_true(result_random, "Random listener with 1.0 chance should be true")
	
	# 4. KEYBOARD Listener (Input required, but we test safe evaluation)
	var listener_key = {
		"name": "listener_key",
		"type": "Listener",
		"brick_type": "Keyboard",
		"properties": { "key": "Space" }
	}
	var result_key = runtime.evaluate_listener(listener_key)
	assert_false(result_key, "Keyboard should be false without input")
	
	# 5. PROPERTY Listener (Requires Parent/Global)
	# Requires setup of variables.
	var parent = self
	parent.set_meta("local_variables", { "my_score": 10 })
	
	var listener_prop = {
		"name": "listener_prop",
		"type": "Listener",
		"brick_type": "Variable",
		"properties": { 
			"scope": "Local",
			"property_name": "my_score",
			"value": "10",
			"comparison": "Equal"
		}
	}
	var result_prop = runtime.evaluate_listener(listener_prop)
	assert_true(result_prop, "Property listener should match meta")
	
	# 6. MESSAGE Listener
	# Relies on received_messages array in runtime.
	# We can't easily injection messages without private access or broadcast.
	var listener_msg = {
		"name": "listener_msg",
		"type": "Listener",
		"brick_type": "Message",
		"properties": { "subject": "test" }
	}
	var result_msg = runtime.evaluate_listener(listener_msg)
	assert_false(result_msg, "Message listener should be false with no messages")

	# 7. RAY/NEAR/COLLISION/RADAR
	# These require physics space. We just test they handle missing physics gracefully.
	var listener_physics = {
		"name": "listener_ray",
		"type": "Listener",
		"brick_type": "Ray",
		"properties": { "axis": "+Z" }
	}
	# Might warn about no physics/collider but shouldn't crash.
	var result_ray = runtime.evaluate_listener(listener_physics)
	assert_false(result_ray, "A Ray with nothing in front of it reports no hit")

	runtime.free()

func test_collision_listener_enables_contact_monitor_3d():
	var runtime = LogicBrickRuntime.new()
	var body = RigidBody3D.new()
	body.name = "CollisionListener3DHost"
	add_child(body)
	body.add_child(runtime)
	body.set_contact_monitor(false)
	body.set_max_contacts_reported(0)

	assert_false(body.is_contact_monitor_enabled(), "Precondition - contact monitor disabled")
	assert_eq(body.get_max_contacts_reported(), 0, "Precondition - no contacts reported")

	var listener = {
		"name": "collision_listener_3d",
		"type": "Listener",
		"brick_type": "Collision",
		"properties": {"collision_type": "Any"}
	}

	runtime.evaluate_listener(listener)

	assert_true(body.is_contact_monitor_enabled(), "Collision listener should enable contact monitor")
	assert_true(body.get_max_contacts_reported() >= 8, "Collision listener should ensure at least 8 contacts")

	body.queue_free()

func test_collision_listener_enables_contact_monitor_2d():
	var runtime = LogicBrickRuntime.new()
	var body = RigidBody2D.new()
	body.name = "CollisionListener2DHost"
	add_child(body)
	body.add_child(runtime)
	body.set_contact_monitor(false)
	body.set_max_contacts_reported(0)

	assert_false(body.is_contact_monitor_enabled(), "Precondition - contact monitor disabled (2D)")
	assert_eq(body.get_max_contacts_reported(), 0, "Precondition - no contacts reported (2D)")

	var listener = {
		"name": "collision_listener_2d",
		"type": "Listener",
		"brick_type": "Collision",
		"properties": {"collision_type": "Any"}
	}

	runtime.evaluate_listener(listener)

	assert_true(body.is_contact_monitor_enabled(), "Collision listener should enable contact monitor (2D)")
	assert_true(body.get_max_contacts_reported() >= 8, "Collision listener should ensure at least 8 contacts (2D)")

	body.queue_free()

func test_cursor_listener_writes_position_components_and_world_2d():
	var host := Node2D.new()
	host.name = "CursorListenerHost"
	add_child(host)

	var runtime = LogicBrickRuntime.new()
	host.add_child(runtime)
	runtime.mouse_state["mouse_delta"] = Vector2.ZERO

	var listener = {
		"name": "cursor_listener_always",
		"type": "Listener",
		"brick_type": "Cursor",
		"properties": {
			"mode": "Always",
			"scope": "Local",
			"variable_name": "cursor_position",
			"prefix": "cursor",
			"write_components": true,
			"write_world_2d": true
		}
	}

	assert_true(runtime.evaluate_listener(listener), "Cursor Always mode should fire every tick")
	var expected_position: Vector2 = runtime.mouse_state.get("mouse_position", Vector2.ZERO)
	var expected_world_2d: Vector2 = runtime.mouse_state.get("mouse_position_world_2d", expected_position)
	var locals: Dictionary = host.get_meta("local_variables", {})
	assert_eq(locals.get("cursor_position"), expected_position, "Cursor listener should write the runtime-refreshed screen position Vector2")
	assert_eq(locals.get("cursor_x"), expected_position.x, "Cursor listener should write X component")
	assert_eq(locals.get("cursor_y"), expected_position.y, "Cursor listener should write Y component")
	assert_eq(locals.get("cursor_world_2d"), expected_world_2d, "Cursor listener should write optional world 2D position")

	host.queue_free()

func test_cursor_listener_moved_respects_threshold():
	var host := Node2D.new()
	host.name = "CursorMovedHost"
	add_child(host)

	var runtime = LogicBrickRuntime.new()
	host.add_child(runtime)
	runtime.mouse_state["mouse_position"] = Vector2(1, 1)
	runtime.mouse_state["mouse_position_world_2d"] = Vector2(1, 1)
	runtime.mouse_state["mouse_delta"] = Vector2(2, 0)

	var listener = {
		"name": "cursor_listener_moved",
		"type": "Listener",
		"brick_type": "Cursor",
		"properties": {
			"mode": "Moved",
			"scope": "Local",
			"variable_name": "cursor_position",
			"prefix": "cursor",
			"movement_threshold": 4.0,
			"write_components": false,
			"write_world_2d": false
		}
	}

	assert_false(runtime.evaluate_listener(listener), "Cursor Moved should stay inactive below threshold")
	runtime.mouse_state["mouse_delta"] = Vector2(5, 0)
	assert_true(runtime.evaluate_listener(listener), "Cursor Moved should fire when delta reaches threshold")

	host.queue_free()

# Performance (a large 3D scene ran at 4 FPS): Near in Group mode reads the group's members instead of sweeping a physics sphere
# through the world every tick - same results: the group's collision body is found among 100 closer boxes, a plain
# node in the group is not, and Reset Distance still lets it go.
func test_near_group_finds_its_target_among_many_colliders():
	var host := Node3D.new()
	host.name = "NearGroupHost"
	add_child(host)
	var runtime = LogicBrickRuntime.new()
	host.add_child(runtime)
	for i in 100:
		var crate := StaticBody3D.new()
		var cs := CollisionShape3D.new()
		cs.shape = BoxShape3D.new()
		crate.add_child(cs)
		host.add_child(crate)
		crate.position = Vector3(cos(i * 0.0628) * (1.0 + (i % 3) * 0.6), 0, sin(i * 0.0628) * (1.0 + (i % 3) * 0.6))
	var prey := StaticBody3D.new()
	prey.name = "Prey"
	var ps := CollisionShape3D.new()
	ps.shape = SphereShape3D.new()
	prey.add_child(ps)
	prey.add_to_group("prey")
	host.add_child(prey)
	prey.position = Vector3(0, 0, 4.0)
	var hidden := Node3D.new()   # a plain node in the group is not a collision object: never found (as before)
	hidden.add_to_group("prey")
	host.add_child(hidden)
	hidden.position = Vector3(0, 0, 0.5)
	await get_tree().physics_frame
	var listener := {"name": "near_group", "type": "Listener", "brick_type": "Near",
		"properties": {"target_mode": "Group", "group_name": "prey", "distance": 5.0, "reset_distance": 6.0,
			"expose_data": true, "expose_closest_var": "closest"}}
	assert_true(runtime.evaluate_listener(listener), "the prey 4 m away is near, behind 100 closer boxes")
	var locals: Dictionary = host.get_meta("local_variables", {})
	assert_eq(str(locals.get("closest", "")), "Prey", "the closest group member is the collision body, not the plain node")
	prey.position = Vector3(0, 0, 7.0)
	await get_tree().physics_frame
	assert_false(runtime.evaluate_listener(listener), "beyond Reset Distance it is no longer near")
	host.queue_free()
