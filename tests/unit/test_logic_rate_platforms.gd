extends GutTest
## 2.0.1: a character on a moving platform, with GDLink's logic running at another rate than Godot's physics.
## Godot's move_and_slide() carries the character with the platform for one physics step, and adds the platform's
## velocity once when the character leaves it. Called once per logic tick, that carried it half as far at 60 Hz logic
## and 120 Hz physics. The ride and the speed kept after leaving must not depend on the logic rate.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const PLATFORM_SPEED := 4.0
const PIXELS := 100.0
const FRAMES := 60
## [name, physics steps between logic ticks (repeated), ticks run then, steps one tick covers].
## The last one is 60 Hz logic in 90 Hz physics, where the gaps alternate.
const RATES := [
	["same rate", [1], 1, 1.0], ["half rate", [2], 1, 2.0],
	["double rate", [1], 2, 0.5], ["60 in 90", [1, 2], 1, 1.5]]

var _stage: Node
var _runtime: Node
var _body: Node
var _idle := {}


func _step() -> float:
	return get_physics_process_delta_time() if get_physics_process_delta_time() > 0.0 \
		else 1.0 / Engine.physics_ticks_per_second


## Rides for FRAMES physics steps, then jumps. `every` physics steps make one logic tick; `calls` ticks run in it.
## Returns [distance carried, speed kept after the jump, height gained or lost while riding].
func _ride(three_d: bool, every: int, calls: int, velocity: Vector2 = Vector2(PLATFORM_SPEED, 0.0),
		floor_layers: int = 0xFFFFFFFF, on_leave: int = 0) -> Array:
	var root: Node = Node3D.new() if three_d else Node2D.new()
	add_child(root)
	var platform: Node = StaticBody3D.new() if three_d else StaticBody2D.new()
	platform.add_child(_box(three_d, Vector3(40.0, 1.0, 4.0)))
	platform.constant_linear_velocity = Vector3(velocity.x, velocity.y, 0.0) if three_d \
		else Vector2(velocity.x, -velocity.y) * PIXELS
	root.add_child(platform)
	var body: Node = CharacterBody3D.new() if three_d else CharacterBody2D.new()
	body.add_child(_box(three_d, Vector3(0.5, 1.0, 0.5)))
	body.position = Vector3(-10.0, 1.01, 0.0) if three_d else Vector2(-10.0, -1.01) * PIXELS
	body.platform_floor_layers = floor_layers
	body.platform_on_leave = on_leave
	root.add_child(body)
	var runtime = RuntimeCompat.new()
	body.add_child(runtime)
	await get_tree().physics_frame
	var idle := {"name": "idle", "category": "Executor", "brick_type": "Motion3D" if three_d else "Motion2D",
		"properties": {"physics_mode": "Character", "motion_type": "move", "vector": Vector3.ZERO, "speed": 0.0}}
	runtime.execute_executor(idle)
	var tick := _step() * every / calls
	for i in 20:
		await get_tree().physics_frame
		if i % every == 0:
			_tick(runtime, idle, tick, calls)
	var start: Vector2 = _place(body, three_d)
	for i in FRAMES:
		await get_tree().physics_frame
		if i % every == 0:
			_tick(runtime, idle, tick, calls)
	var ridden: Vector2 = _place(body, three_d) - start
	var on_floor: bool = body.is_on_floor()
	# Off the ground: up fast enough to clear the platform in one tick.
	body.velocity.y = 12.0 if three_d else -12.0 * PIXELS
	_tick(runtime, idle, tick, 1)
	var kept: float = body.velocity.x if three_d else body.velocity.x / PIXELS
	root.free()
	await get_tree().physics_frame
	return [ridden.x, kept, ridden.y, on_floor]


func _tick(runtime: Node, brick: Dictionary, tick: float, calls: int) -> void:
	for c in calls:
		runtime._adapter.runtime._tick_delta = tick
		runtime.execute_executor(brick)


func _place(body: Node, three_d: bool) -> Vector2:
	return Vector2(body.position.x, body.position.y) if three_d else Vector2(body.position.x, -body.position.y) / PIXELS


func _box(three_d: bool, size: Vector3) -> Node:
	if three_d:
		var c3 := CollisionShape3D.new()
		c3.shape = BoxShape3D.new()
		c3.shape.size = size
		return c3
	var c2 := CollisionShape2D.new()
	c2.shape = RectangleShape2D.new()
	c2.shape.size = Vector2(size.x, size.y) * PIXELS
	return c2


func _check(three_d: bool) -> void:
	var label := "3D" if three_d else "2D"
	var full := PLATFORM_SPEED * _step() * FRAMES
	for rate in [[1, 1, "same rate"], [2, 1, "logic at half the physics rate"], [1, 2, "logic at twice the physics rate"]]:
		var r: Array = await _ride(three_d, rate[0], rate[1])
		assert_true(r[3], "%s, %s: still on the platform" % [label, rate[2]])
		assert_almost_eq(r[0], full, full * 0.03, "%s, %s: carried as far as the platform moves" % [label, rate[2]])
		assert_almost_eq(r[1], PLATFORM_SPEED, 0.05, "%s, %s: keeps the platform's speed" % [label, rate[2]])


func test_platform_carries_a_2d_character_at_any_logic_rate():
	await _check(false)


func test_platform_carries_a_3d_character_at_any_logic_rate():
	await _check(true)


func test_character_that_ignores_platforms_is_not_carried():
	for three_d in [false, true]:
		var r: Array = await _ride(three_d, 2, 1, Vector2(PLATFORM_SPEED, 0.0), 0)
		assert_almost_eq(r[0], 0.0, 0.01, "Platform floor layers empty: not carried")
		assert_almost_eq(r[1], 0.0, 0.01, "Platform floor layers empty: no speed added on leaving")


func test_platform_on_leave_setting_is_kept():
	for three_d in [false, true]:
		var r: Array = await _ride(three_d, 2, 1, Vector2(PLATFORM_SPEED, 0.0), 0xFFFFFFFF, 2)
		assert_almost_eq(r[1], 0.0, 0.01, "On Leave = Do Nothing: no speed added")


# ---- Platforms that really move -------------------------------------------------------------------------------------
# AnimatableBody nodes moved every physics step, so Godot's physics works out their velocity itself. A character is
# compared with the platform under it, whatever the logic rate.


func _stage_body(three_d: bool, at: Vector2, settings: Dictionary = {}) -> void:
	_body = CharacterBody3D.new() if three_d else CharacterBody2D.new()
	_body.add_child(_box(three_d, Vector3(0.5, 1.0, 0.5)))
	if not three_d:
		_body.floor_snap_length = 10.0  # 10 cm, as in 3D; Godot's 1 pixel loses a sinking platform at any rate
	for key in settings:
		_body.set(key, settings[key])
	_put(_body, at)
	_stage.add_child(_body)
	_runtime = RuntimeCompat.new()
	_body.add_child(_runtime)
	_idle = {"name": "idle", "category": "Executor", "brick_type": "Motion3D" if three_d else "Motion2D",
		"properties": {"physics_mode": "Character", "motion_type": "move", "vector": Vector3.ZERO, "speed": 0.0}}


func _stage_platform(three_d: bool, at: Vector2, size: Vector3, layer: int = 1) -> Node:
	var p: Node = AnimatableBody3D.new() if three_d else AnimatableBody2D.new()
	p.sync_to_physics = false
	p.collision_layer = layer
	p.add_child(_box(three_d, size))
	_put(p, at)
	_stage.add_child(p)
	return p


func _put(node: Node, at: Vector2) -> void:
	node.position = Vector3(at.x, at.y, node.position.z) if node is Node3D else Vector2(at.x, -at.y) * PIXELS


## Runs `steps` physics steps; `move` places the platforms for each step before the logic tick, as a game does.
func _play(rate: Array, steps: int, move: Callable) -> void:
	if _runtime._adapter == null:
		await get_tree().physics_frame
		_runtime.execute_executor(_idle)  # the first call creates the runtime
	var gaps: Array = rate[1]
	var wait: int = gaps[0]
	var turn := 0
	for i in steps:
		await get_tree().physics_frame
		move.call(i)
		wait -= 1
		if wait > 0:
			continue
		turn += 1
		wait = gaps[turn % gaps.size()]
		_tick(_runtime, _idle, _step() * rate[3], rate[2])


func _case(three_d: bool, rate: Array) -> String:
	return "%s, %s" % ["3D" if three_d else "2D", rate[0]]


func _begin(three_d: bool) -> void:
	_stage = Node3D.new() if three_d else Node2D.new()
	add_child(_stage)
	await get_tree().physics_frame


func _end() -> void:
	_stage.free()
	await get_tree().physics_frame


func test_a_platform_that_changes_direction_keeps_its_character():
	for three_d in [false, true]:
		for rate in RATES:
			await _begin(three_d)
			var platform := _stage_platform(three_d, Vector2.ZERO, Vector3(8.0, 1.0, 4.0))
			_stage_body(three_d, Vector2(0.0, 1.01))
			await _play(rate, 24, func(_i): pass)
			var off := _place(_body, three_d) - _place(platform, three_d)
			# Right for 24 steps, up and left for 24, down and left for 24: 4 m/s, then other velocities at once.
			var at := [Vector2.ZERO]
			await _play(rate, 72, func(i):
				at[0] += [Vector2(4, 0), Vector2(-3, 1), Vector2(-2, -1)][i / 24] * _step()
				_put(platform, at[0]))
			await _play(rate, 6, func(_i): pass)
			var now := _place(_body, three_d) - _place(platform, three_d)
			assert_almost_eq(now.x, off.x, 0.09, _case(three_d, rate) + ": stands where it stood")
			assert_almost_eq(now.y, off.y, 0.05, _case(three_d, rate) + ": still on top")
			assert_true(_body.is_on_floor(), _case(three_d, rate) + ": on the floor")
			await _end()


func test_a_turntable_carries_its_character_round():
	var ends := []
	for rate in RATES:
		await _begin(true)
		var table := _stage_platform(true, Vector2.ZERO, Vector3(8.0, 1.0, 8.0))
		_stage_body(true, Vector2(2.0, 1.01))
		await _play(rate, 24, func(_i): pass)
		await _play(rate, 60, func(_i): table.rotate_y(1.5 * _step()))
		var flat := Vector2(_body.position.x, _body.position.z)
		ends.append(rad_to_deg(-flat.angle()))
		assert_almost_eq(flat.length(), 2.0, 0.12, "%s: keeps its distance from the middle" % rate[0])
		await _end()
	var turned := rad_to_deg(1.5 * _step() * 60)
	for i in ends.size():
		assert_almost_eq(ends[i], turned, turned * 0.05, "%s: turned as far as the table" % RATES[i][0])


## Two platforms side by side, the character on the seam's left, touching both in a snap test only at its edge.
func test_only_the_platform_under_the_character_counts_for_its_layers():
	for three_d in [false, true]:
		for rate in RATES:
			for floor_layers in [1, 2]:
				await _begin(three_d)
				var left := _stage_platform(three_d, Vector2(-2.0, 0.0), Vector3(4.0, 1.0, 4.0), 2)
				var right := _stage_platform(three_d, Vector2(2.001, 0.0), Vector3(4.0, 1.0, 4.0), 1)
				_stage_body(three_d, Vector2(-0.6, 1.01), {"collision_mask": 3, "platform_floor_layers": floor_layers})
				await _play(rate, 24, func(_i): pass)
				var from := _place(_body, three_d).x
				var at := [0.0]
				await _play(rate, 24, func(_i):
					at[0] -= 3.0 * _step()
					_put(left, Vector2(-2.0 + at[0], 0.0)))
				var moved := _place(_body, three_d).x - from
				var want: float = at[0] if floor_layers == 2 else 0.0
				assert_almost_eq(moved, want, 0.12,
					_case(three_d, rate) + ": platform on layer 2, carried by layer %d" % floor_layers)
				assert_not_null(right)
				await _end()


## The character falls along the wall in both runs; the wall adds its own way only when its layer counts.
func test_a_moving_wall_follows_the_wall_layers():
	for three_d in [false, true]:
		for rate in RATES:
			var fell := []
			for wall_layers in [0, 2]:
				await _begin(three_d)
				var wall := _stage_platform(three_d, Vector2(1.0, 0.0), Vector3(1.0, 40.0, 4.0), 2)
				_stage_body(three_d, Vector2(0.24, 0.0), {"collision_mask": 2, "platform_wall_layers": wall_layers})
				_idle.properties.vector = Vector3(1, 0, 0)
				_idle.properties.speed = 0.5 if three_d else 0.5 * PIXELS
				await _play(rate, 24, func(_i): pass)
				assert_true(_body.is_on_wall(), _case(three_d, rate) + ": leans on the wall")
				var from := _place(_body, three_d).y
				var at := [0.0]
				await _play(rate, 24, func(_i):
					at[0] += 3.0 * _step()
					_put(wall, Vector2(1.0, at[0])))
				fell.append(_place(_body, three_d).y - from)
				await _end()
			assert_almost_eq(fell[1] - fell[0], 3.0 * _step() * 24, 0.08,
				_case(three_d, rate) + ": lifted by the wall only when its layer counts")


func test_leaving_a_sinking_platform_follows_the_on_leave_setting():
	for three_d in [false, true]:
		for rate in RATES:
			for on_leave in [0, 1, 2]:
				await _begin(three_d)
				var platform := _stage_platform(three_d, Vector2.ZERO, Vector3(20.0, 1.0, 4.0))
				_stage_body(three_d, Vector2(0.0, 1.01), {"platform_on_leave": on_leave})
				await _play(rate, 24, func(_i): pass)
				var at := [Vector2.ZERO]
				await _play(rate, 24, func(_i):
					at[0] += Vector2(3.0, -2.0) * _step()
					_put(platform, at[0]))
				assert_true(_body.is_on_floor(), _case(three_d, rate) + ": sinks with the platform")
				var up := 12.0
				_body.velocity.y = up if three_d else -up * PIXELS
				await get_tree().physics_frame
				at[0] += Vector2(3.0, -2.0) * _step()
				_put(platform, at[0])
				_tick(_runtime, _idle, _step() * rate[3], 1)
				var left: Variant = _body.velocity
				var kept := Vector2(left.x, left.y) if three_d else Vector2(left.x, -left.y) / PIXELS
				var want: Vector2 = [Vector2(3, up - 2), Vector2(3, up), Vector2(0, up)][on_leave]
				assert_almost_eq(kept.x, want.x, 0.05, _case(three_d, rate) + ", On Leave %d: sideways" % on_leave)
				assert_almost_eq(kept.y, want.y, 0.6, _case(three_d, rate) + ", On Leave %d: upwards" % on_leave)
				await _end()


func test_a_platform_that_is_gone_or_stops_no_longer_carries():
	for three_d in [false, true]:
		for rate in RATES:
			for gone in [true, false]:
				await _begin(three_d)
				var platform := _stage_platform(three_d, Vector2.ZERO, Vector3(20.0, 1.0, 4.0))
				_stage_body(three_d, Vector2(0.0, 1.01), {"platform_on_leave": 2})
				var at := [0.0]
				await _play(rate, 24, func(_i):
					at[0] += 4.0 * _step()
					_put(platform, Vector2(at[0], 0.0)))
				if gone:
					platform.free()
				await _play(rate, 4, func(_i): pass)
				var from := _place(_body, three_d).x
				await _play(rate, 24, func(_i): pass)
				assert_almost_eq(_place(_body, three_d).x, from, 0.01,
					_case(three_d, rate) + (": removed" if gone else ": stopped"))
				await _end()
