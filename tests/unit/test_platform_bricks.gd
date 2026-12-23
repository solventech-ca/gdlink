extends GutTest
## A Motion character on a platform that GDLink's own bricks move (Path, or Motion's Simple Move), as in a real game.
## A brick moves its platform once per logic tick, so with other rates than the physics Godot reports the platform's
## speed in bursts; a body's own constant velocity on top of its movement counts double. Whatever moves the platform,
## whichever brick runs first, the character must stay where it stands.
## 3D runs on the project's physics engine; set 3d/physics_engine to GodotPhysics3D to check the other one.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const PIXELS := 100.0
const SPEED := 2.0
## [name, physics steps one logic tick covers]
const RATES := [["same rate", 1.0], ["half rate", 2.0], ["double rate", 0.5], ["80 in 120", 1.5]]

var _stage: Node
var _platform: Node
var _rider: Node
var _order: Array
var _frame := 0


func _ticks(f: int, every: float) -> int:
	return floori((f + 1) / every) - floori(f / every)


func _to(three_d: bool, v: Vector3) -> Variant:
	return v if three_d else Vector2(v.x, -v.y) * PIXELS


func _place(node: Node) -> Vector3:
	return node.global_position if node is Node3D \
		else Vector3(node.global_position.x, -node.global_position.y, 0.0) / PIXELS


func _box(three_d: bool, size: Vector3) -> Node:
	var shape: Node = CollisionShape3D.new() if three_d else CollisionShape2D.new()
	shape.shape = BoxShape3D.new() if three_d else RectangleShape2D.new()
	shape.shape.size = size if three_d else Vector2(size.x, size.y) * PIXELS
	return shape


## `mover`: "Path" or "Simple". `way`: where the platform goes.
## `child`: the brick sits on a parent node of the platform.
## `sync`: the platform's Sync to Physics, which is on in every new AnimatableBody.
func _build(three_d: bool, mover: String, way: Vector3, child := false, sync := true,
		rider_first := false) -> void:
	_stage = Node3D.new() if three_d else Node2D.new()
	add_child(_stage)
	var path: Node = Path3D.new() if three_d else Path2D.new()
	path.curve = Curve3D.new() if three_d else Curve2D.new()
	path.curve.add_point(_to(three_d, Vector3.ZERO))
	path.curve.add_point(_to(three_d, way * 12.0))
	_stage.add_child(path)
	_platform = AnimatableBody3D.new() if three_d else AnimatableBody2D.new()
	_platform.sync_to_physics = sync
	_platform.add_child(_box(three_d, Vector3(6, 1, 4)))
	var host := _platform
	if child:
		host = Node3D.new() if three_d else Node2D.new()
		host.add_child(_platform)
	_stage.add_child(host)
	_rider = CharacterBody3D.new() if three_d else CharacterBody2D.new()
	_rider.add_child(_box(three_d, Vector3(0.5, 1, 0.5)))
	_rider.position = _to(three_d, Vector3(0, 1.01, 0))
	_stage.add_child(_rider)
	var speed := SPEED if three_d else SPEED * PIXELS
	var motion := "Motion3D" if three_d else "Motion2D"
	var move := {"brick_type": "Path", "properties": {"path_node": str(path.get_path()), "movement_speed": speed}}
	if mover == "Simple":
		move = {"brick_type": motion, "properties": {"physics_mode": "Simple", "motion_type": "move",
			"vector": way if three_d else Vector3(way.x, -way.y, 0.0), "speed": speed, "use_local_space": false}}
	var idle := {"brick_type": motion, "properties": {"physics_mode": "Character", "motion_type": "move",
		"vector": Vector3.ZERO, "speed": 0.0}}
	_order = [[host, move], [_rider, idle]]
	if rider_first:
		_order.reverse()
	for part in _order:
		part[1].merge({"name": "brick", "category": "Executor"})
		var runtime := RuntimeCompat.new()
		part[0].add_child(runtime)
		part[0] = runtime
	await get_tree().physics_frame
	for part in _order:
		part[0].execute_executor(part[1])  # the first call creates the runtime
	_frame = 0


func _play(every: float, frames: int) -> void:
	for f in frames:
		await get_tree().physics_frame
		for t in _ticks(_frame, every):
			_tick(every)
		_frame += 1


func _tick(every: float) -> void:
	for part in _order:
		part[0]._adapter.runtime._tick_delta = every * get_physics_process_delta_time()
		part[0].execute_executor(part[1])


func _end() -> void:
	_stage.free()
	await get_tree().physics_frame


func _rides_along(three_d: bool, mover: String, way: Vector3, child: bool, sync: bool) -> void:
	for rider_first in [false, true]:
		for rate in RATES:
			var label := "%s, %s%s%s, %s first, %s" % ["3D" if three_d else "2D", mover, " on a parent" if child else "",
				"" if sync else ", no sync", "rider" if rider_first else "platform", rate[0]]
			await _build(three_d, mover, way, child, sync, rider_first)
			await _play(rate[1], 12)
			# Only the rider is read here: reading a node's place can hide that Godot was never told about its move.
			var rider_from := _place(_rider)
			await _play(rate[1], 48)
			var went := _place(_rider) - rider_from
			var want := way * SPEED * 48 * get_physics_process_delta_time()
			assert_almost_eq(went.x, want.x, 0.04, label + ": carried sideways")
			assert_almost_eq(went.y, want.y, 0.04, label + ": carried up")
			assert_true(_rider.is_on_floor(), label + ": still on it")
			assert_almost_eq(_place(_platform).distance_to(way * SPEED * 60 * get_physics_process_delta_time()), 0.0,
				0.06, label + ": the platform runs at its speed")
			await _end()


func test_path_platform_carries_its_rider():
	for three_d in [false, true]:
		await _rides_along(three_d, "Path", Vector3(1, 0, 0), false, true)
		await _rides_along(three_d, "Path", Vector3(0.8, 0.6, 0), false, true)


func test_simple_move_platform_carries_its_rider():
	for three_d in [false, true]:
		await _rides_along(three_d, "Simple", Vector3(1, 0, 0), false, true)
		await _rides_along(three_d, "Simple", Vector3(1, 0, 0), false, false)
		await _rides_along(three_d, "Simple", Vector3(0, 1, 0), false, true)


func test_platform_under_a_moving_parent_carries_its_rider():
	for three_d in [false, true]:
		for mover in ["Path", "Simple"]:
			await _rides_along(three_d, mover, Vector3(1, 0, 0), true, true)


func _platform_below(three_d: bool, parent: Node, top_level := false) -> Node:
	var body: Node = AnimatableBody3D.new() if three_d else AnimatableBody2D.new()
	body.add_child(_box(three_d, Vector3.ONE))
	body.top_level = top_level
	parent.add_child(body)
	return body


## Only what moves along may lose Sync to Physics: a Top Level node keeps its own place in the world, and Godot passes
## no movement through a plain Node, nor from 2D to 3D or back.
func test_only_bodies_that_move_along_lose_sync_to_physics():
	for three_d in [false, true]:
		for mover in ["Path", "Simple"]:
			var label := "%s, %s: " % ["3D" if three_d else "2D", mover]
			await _build(three_d, mover, Vector3(1, 0, 0), true)
			var host := _platform.get_parent()
			var own_place := _platform_below(three_d, host, true)
			var below_own_place := _platform_below(three_d, own_place)
			var plain := Node.new()
			host.add_child(plain)
			var below_plain := _platform_below(three_d, plain)
			var other: Node = Node2D.new() if three_d else Node3D.new()
			host.add_child(other)
			var below_other := _platform_below(three_d, other)
			host.top_level = true  # the node the brick itself moves counts, whatever its own Top Level says
			await _play(1.0, Engine.physics_ticks_per_second + 10)  # bodies are looked for once a second
			assert_false(_platform.sync_to_physics, label + "a body below the moved node")
			assert_true(own_place.sync_to_physics, label + "a Top Level body keeps its setting")
			assert_true(below_own_place.sync_to_physics, label + "so does a body below it")
			assert_true(below_plain.sync_to_physics, label + "and a body below a plain Node")
			assert_true(below_other.sync_to_physics, label + "and a body below a node of the other dimension")
			assert_almost_eq(_place(below_other).x, 0.0, 0.001, label + "which did not move either")
			assert_almost_eq(_place(own_place).x, 0.0, 0.001, label + "the Top Level body did not move")
			await _end()


func test_a_layer_the_rider_ignores_does_not_carry():
	for three_d in [false, true]:
		for mover in ["Path", "Simple"]:
			for rate in RATES:
				await _build(three_d, mover, Vector3(1, 0, 0))
				_rider.platform_floor_layers = 2
				await _play(rate[1], 36)
				assert_almost_eq(_place(_rider).x, 0.0, 0.01, "%s %s, %s: not carried" % [_stage.get_class(), mover, rate[0]])
				assert_true(_rider.is_on_floor(), "%s %s, %s: stands on it" % [_stage.get_class(), mover, rate[0]])
				await _end()


func test_jumping_off_keeps_the_platform_speed_once():
	for three_d in [false, true]:
		for mover in ["Path", "Simple"]:
			for rider_first in [false, true]:
				for rate in RATES:
					await _build(three_d, mover, Vector3(1, 0, 0), false, true, rider_first)
					await _play(rate[1], 48)
					_rider.velocity = _to(three_d, Vector3(0, 12, 0))
					await _play(rate[1], 3)
					var kept: float = _rider.velocity.x if three_d else _rider.velocity.x / PIXELS
					assert_almost_eq(kept, SPEED, 0.05, "%s %s, %s first, %s" % [_stage.get_class(), mover,
						"rider" if rider_first else "platform", rate[0]])
					await _end()


## A conveyor belt that itself moves: both count, once each. (Path clears the belt speed of the platform it moves.)
func test_a_belt_on_a_moving_platform_adds_its_own_speed():
	for three_d in [false, true]:
		for rate in RATES:
			await _build(three_d, "Simple", Vector3(1, 0, 0))
			_platform.constant_linear_velocity = _to(three_d, Vector3(1, 0, 0))
			await _play(rate[1], 12)
			var from := _place(_rider).x
			await _play(rate[1], 36)
			assert_almost_eq(_place(_rider).x - from, (SPEED + 1.0) * 36 * get_physics_process_delta_time(), 0.05,
				"%s, %s: platform and belt" % [_stage.get_class(), rate[0]])
			await _end()
