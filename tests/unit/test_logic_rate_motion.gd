extends GutTest
## 2.0.1: motion applied once per logic tick must cover the time that tick really spans.
## Godot's move_and_slide() and apply_*_force() cover one physics step. When GDLink's logic tick spans two physics
## steps (logic at half the physics rate, e.g. 60 Hz logic with 120 Hz physics), 2.0 moved characters and pushed
## rigid bodies at half strength. Here the physics step stays as the test runs it, and the runtime's logic tick is set
## to one and then two physics steps: a two-step tick must move twice as far and push twice as hard.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const SPEED := 300.0
const FORCE := 600.0


func _step() -> float:
	return get_physics_process_delta_time() if get_physics_process_delta_time() > 0.0 \
		else 1.0 / Engine.physics_ticks_per_second


func _move_right() -> Dictionary:
	return {"name": "move_right", "category": "Executor", "brick_type": "Motion2D",
		"properties": {"physics_mode": "Character", "motion_type": "Top-Down", "use_local_space": false,
			"vector": Vector3(1, 0, 0), "speed": SPEED}}


## Distance the second (measured) tick moves a floating character.
func _character_distance(steps: float) -> Array:
	var root := Node2D.new()
	add_child(root)
	var host := CharacterBody2D.new()
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	shape.shape.radius = 8.0
	host.add_child(shape)
	root.add_child(host)
	var runtime = RuntimeCompat.new()
	host.add_child(runtime)
	await get_tree().physics_frame
	runtime.execute_executor(_move_right())
	var start := host.global_position.x
	runtime._adapter.runtime._tick_delta = _step() * steps
	runtime.execute_executor(_move_right())
	var result := [host.global_position.x - start, host.velocity.x]
	root.free()
	await get_tree().physics_frame
	return result


func test_character_moves_the_whole_tick():
	var one: Array = await _character_distance(1.0)
	var two: Array = await _character_distance(2.0)
	assert_almost_eq(one[0], SPEED * _step(), 0.05, "Tick = one physics step: moves speed x step")
	assert_almost_eq(two[0], SPEED * _step() * 2.0, 0.05, "Tick = two physics steps: moves twice as far (2.0: half)")
	assert_almost_eq(two[1], SPEED, 0.5, "The body still reports its real velocity after the move")


## Velocity a Force-mode push gives a RigidBody2D (1 kg, no gravity, no damping) for one measured tick.
func _push_velocity(steps: float) -> float:
	var root := Node2D.new()
	add_child(root)
	var body := RigidBody2D.new()
	body.gravity_scale = 0.0
	body.linear_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	body.linear_damp = 0.0
	body.mass = 1.0
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	body.add_child(shape)
	root.add_child(body)
	var runtime = RuntimeCompat.new()
	body.add_child(runtime)
	await get_tree().physics_frame
	var push := {"name": "push", "category": "Executor", "brick_type": "Motion2D",
		"properties": {"physics_mode": "Force", "motion_type": "move", "use_local_space": false,
			"force": Vector3(FORCE, 0, 0)}}
	runtime.execute_executor({"name": "idle", "category": "Executor", "brick_type": "Motion2D",
		"properties": {"physics_mode": "Force", "motion_type": "move", "force": Vector3.ZERO, "speed": 0.0}})
	runtime._adapter.runtime._tick_delta = _step() * steps
	runtime.execute_executor(push)
	await get_tree().physics_frame
	await get_tree().physics_frame
	var v := body.linear_velocity.x
	root.free()
	await get_tree().physics_frame
	return v


func test_force_pushes_for_the_whole_tick():
	var one := await _push_velocity(1.0)
	var two := await _push_velocity(2.0)
	assert_almost_eq(one, FORCE * _step(), 0.5, "Tick = one physics step: force x step")
	assert_almost_eq(two, FORCE * _step() * 2.0, 0.5, "Tick = two physics steps: twice the push (2.0: half)")
