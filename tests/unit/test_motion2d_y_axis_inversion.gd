@tool
extends GutTest

## test_motion2d_y_axis_inversion.gd
## Regression test for BUG: Motion 2D Y-axis inverted
## P1 - HIGH: Y-axis movement should follow Godot 2D coordinate system (Y-down is positive)

var LogicBrickRuntime = load("res://tests/unit/helpers/runtime_compat.gd")

func before_all():
	print("=== Motion2D Y-Axis Test Suite ===")
	print("Godot 2D Coordinate System:")
	print("  +X = Right")
	print("  +Y = Down (IMPORTANT!)")
	print("  -Y = Up")

## TEST 1: Positive Y Should Move DOWN
func test_positive_y_moves_down():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	character.name = "TestChar"
	add_child(character)
	character.add_child(runtime)

	# Initial position
	character.global_position = Vector2(0, 0)

	# Motion2D brick with +Y (should move DOWN)
	# Use "Top-Down" motion_type to get gravity-free behavior
	var motion_brick = {
		"name": "move_down",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "Top-Down",  # Top-Down disables gravity
			"vector": Vector2(0, 1),  # +Y = Down in Godot 2D
			"speed": 100.0,
			"normalize_diagonal_speed": false,
			"use_local_space": false
		}
	}

	# Execute motion
	runtime.execute_executor(motion_brick, "id_move_down")
	runtime._apply_character_physics()

	# Top-Down mode = FLOATING, no gravity, pure velocity
	assert_gt(character.velocity.y, 0.0, "Positive Y should result in positive velocity (moving DOWN)")
	assert_almost_eq(character.velocity.y, 100.0, 1.0, "Velocity should be ~100 downward (Top-Down has no gravity)")

	character.free()

## TEST 2: Negative Y Should Move UP
func test_negative_y_moves_up():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	character.name = "TestChar"
	add_child(character)
	character.add_child(runtime)

	character.global_position = Vector2(0, 100)

	# Motion2D brick with -Y (should move UP)
	# Use "Top-Down" motion_type to get gravity-free behavior
	var motion_brick = {
		"name": "move_up",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "Top-Down",  # Top-Down disables gravity
			"vector": Vector2(0, -1),  # -Y = Up in Godot 2D
			"speed": 100.0,
			"normalize_diagonal_speed": false,
			"use_local_space": false
		}
	}

	# Execute motion
	runtime.execute_executor(motion_brick, "id_move_up")
	runtime._apply_character_physics()

	# Top-Down mode = FLOATING, no gravity, pure velocity
	assert_lt(character.velocity.y, 0.0, "Negative Y should result in negative velocity (moving UP)")
	assert_almost_eq(character.velocity.y, -100.0, 1.0, "Velocity should be ~-100 upward (Top-Down has no gravity)")

	character.free()

## TEST 3: Positive X Should Move RIGHT
func test_positive_x_moves_right():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	character.global_position = Vector2(0, 0)

	# Motion2D brick with +X (should move RIGHT)
	var motion_brick = {
		"name": "move_right",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "move",
			"vector": Vector2(1, 0),  # +X = Right
			"speed": 100.0
		}
	}

	runtime.execute_executor(motion_brick, "id_move_right")
	runtime._apply_character_physics()

	# Velocity.x should be POSITIVE (moving right)
	assert_gt(character.velocity.x, 0.0, "Positive X should result in positive velocity (moving RIGHT)")
	assert_almost_eq(character.velocity.x, 100.0, 1.0, "Velocity should be ~100 rightward")

	character.free()

## TEST 4: Negative X Should Move LEFT
func test_negative_x_moves_left():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	character.global_position = Vector2(100, 0)

	# Motion2D brick with -X (should move LEFT)
	var motion_brick = {
		"name": "move_left",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "move",
			"vector": Vector2(-1, 0),  # -X = Left
			"speed": 100.0
		}
	}

	runtime.execute_executor(motion_brick, "id_move_left")
	runtime._apply_character_physics()

	# Velocity.x should be NEGATIVE (moving left)
	assert_lt(character.velocity.x, 0.0, "Negative X should result in negative velocity (moving LEFT)")
	assert_almost_eq(character.velocity.x, -100.0, 1.0, "Velocity should be ~-100 leftward")

	character.free()

## TEST 5: Diagonal Movement (Down-Right)
func test_diagonal_down_right():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	character.global_position = Vector2(0, 0)

	# Motion2D brick with +X, +Y (should move DOWN-RIGHT)
	var motion_brick = {
		"name": "move_diagonal",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "move",
			"vector": Vector2(1, 1),  # Down-Right
			"speed": 100.0,
			"normalize_diagonal_speed": false  # Don't normalize for this test
		}
	}

	runtime.execute_executor(motion_brick, "id_move_diagonal")
	runtime._apply_character_physics()

	# Both components should be positive
	assert_gt(character.velocity.x, 0.0, "X should be positive (moving RIGHT)")
	assert_gt(character.velocity.y, 0.0, "Y should be positive (moving DOWN)")

	character.free()

## TEST 6: Diagonal Movement (Up-Left)
func test_diagonal_up_left():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	character.global_position = Vector2(100, 100)

	# Motion2D brick with -X, -Y (should move UP-LEFT)
	var motion_brick = {
		"name": "move_diagonal",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "move",
			"vector": Vector2(-1, -1),  # Up-Left
			"speed": 100.0,
			"normalize_diagonal_speed": false
		}
	}

	runtime.execute_executor(motion_brick, "id_move_diagonal")
	runtime._apply_character_physics()

	# Both components should be negative
	assert_lt(character.velocity.x, 0.0, "X should be negative (moving LEFT)")
	assert_lt(character.velocity.y, 0.0, "Y should be negative (moving UP)")

	character.free()

## TEST 7: Simple Physics Mode Y-Axis
func test_simple_physics_y_axis():
	var runtime = LogicBrickRuntime.new()
	var body = RigidBody2D.new()
	body.name = "TestBody"
	add_child(body)
	body.add_child(runtime)

	body.global_position = Vector2(0, 0)

	# Motion2D with Simple physics mode
	var motion_brick = {
		"name": "simple_down",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Simple",
			"motion_type": "move",
			"vector": Vector2(0, 1),  # +Y = Down
			"speed": 100.0
		}
	}

	runtime.execute_executor(motion_brick, "id_simple")

	# Simple mode moves the node itself: +Y in Godot 2D is down.
	assert_gt(body.global_position.y, 0.0, "Simple move with +Y moves the body down (y=%s)" % body.global_position.y)
	assert_almost_eq(body.global_position.x, 0.0, 0.001, "Simple move with +Y does not move it sideways")

	body.free()

## TEST 8: Vector3 to Vector2 Conversion (Y-Z confusion)
func test_vector3_to_vector2_y_mapping():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	# Some implementations might use Vector3 for unified 2D/3D
	# Vector3(x, y, z) should map to Vector2(x, y) for 2D
	# NOT Vector2(x, z) which would invert Y
	var motion_brick = {
		"name": "move_vector3",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "move",
			"vector": Vector3(0, 1, 0),  # Y=1 should move DOWN
			"speed": 100.0
		}
	}

	runtime.execute_executor(motion_brick, "id_vec3")
	runtime._apply_character_physics()

	# CRITICAL: Y component should be positive (down)
	assert_gt(character.velocity.y, 0.0, "Vector3(0,1,0) should move DOWN in 2D")

	character.free()

## TEST 9: Local Space Y-Axis (Rotated Node)
func test_local_space_y_axis_rotated():
	# Top-Down: Local turns the whole vector with the body. Rotated 180 degrees, local +Y points up in the world.
	var top_down := _local_space_velocity("Top-Down", Vector2(0, 1))
	assert_lt(top_down.y, 0.0, "Top-Down, Local +Y on a body rotated 180 degrees moves it up (velocity=%s)" % top_down)

	# Platformer ("move"): Local only turns the horizontal direction (facing); vertical stays world, so gravity and
	# jumps keep working on a turned body (motion2d_executor.cpp, execute_character_move_2d).
	var platformer_x := _local_space_velocity("move", Vector2(1, 0))
	assert_lt(platformer_x.x, 0.0, "Platformer, Local +X on a body rotated 180 degrees moves it left (velocity=%s)" % platformer_x)
	var platformer_y := _local_space_velocity("move", Vector2(0, 1))
	assert_gt(platformer_y.y, 0.0, "Platformer, Local +Y stays world down on a rotated body (velocity=%s)" % platformer_y)


func _local_space_velocity(motion_type: String, vector: Vector2) -> Vector2:
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)
	character.rotation_degrees = 180
	runtime.execute_executor({
		"name": "local_move",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": motion_type,
			"vector": vector,
			"speed": 100.0,
			"use_local_space": true,
		}
	}, "id_local")
	runtime._apply_character_physics()
	var velocity: Vector2 = character.velocity
	character.free()
	return velocity

## TEST 10: Zero Vector (No Movement)
func test_zero_vector_no_movement():
	var runtime = LogicBrickRuntime.new()
	var character = CharacterBody2D.new()
	add_child(character)
	character.add_child(runtime)

	character.velocity = Vector2(50, 50)  # Initial velocity

	# Motion with zero vector - using Top-Down mode for full velocity control
	# (Platformer mode intentionally preserves Y for gravity)
	var motion_brick = {
		"name": "stop",
		"type": "Executor",
		"brick_type": "Motion2D",
		"properties": {
			"physics_mode": "Character",
			"motion_type": "Top-Down",
			"vector": Vector2(0, 0),
			"speed": 100.0
		}
	}

	runtime.execute_executor(motion_brick, "id_stop")
	runtime._apply_character_physics()

	# Should set velocity to zero (Top-Down has full XY control)
	assert_almost_eq(character.velocity.x, 0.0, 0.1, "Zero vector should stop X movement")
	assert_almost_eq(character.velocity.y, 0.0, 0.1, "Zero vector should stop Y movement")

	character.free()
