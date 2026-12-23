extends GutTest
## 2.0.1: bricks with per-second rates (Track To, Edit Object Track To, Path, Servo, SpringArm3D smoothing, Mouse
## gamepad look, Movement listener) run once per GDLink logic tick, so one run must cover the time that tick spans.
## In 2.0 they used Godot's physics step instead: with 60 Hz logic and 120 Hz physics they ran at half speed (and the
## Movement listener read speeds twice too high). Each test runs a brick for one tick of T and of 2T: the change must
## match rate x tick, so a 2T tick changes twice as much. In 2.0 both ticks changed the same amount.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const T := 0.1


func _runtime(host: Node) -> GDLinkRuntimeCompat:
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(rt)
	return rt


func _set_tick(rt: GDLinkRuntimeCompat, tick: float) -> void:
	rt._adapter.runtime._tick_delta = tick


## Sets the brick up (first execute_executor runs it once), then runs exactly one more tick of the given length.
func _run_one_tick(rt: GDLinkRuntimeCompat, brick: Dictionary, tick: float, before := Callable()) -> void:
	rt.execute_executor(brick)
	if before.is_valid():
		before.call()
	_set_tick(rt, tick)
	rt._adapter.run_ticks()


# --- Track To (2D): rotation eases toward the target by tracking_speed x tick ---

func _track_to_turn(tick: float) -> float:
	var root := Node2D.new()
	add_child_autofree(root)
	var host := Node2D.new()
	root.add_child(host)
	var target := Node2D.new()
	target.name = "Goal"
	target.position = Vector2(0, 100)   # a quarter turn away
	root.add_child(target)
	var rt := _runtime(host)
	var before := [0.0]
	_run_one_tick(rt, {"name": "aim", "category": "Executor", "brick_type": "Track To",
		"properties": {"target_object": "Goal", "track_axis": "+X", "tracking_speed": 1.0}}, tick,
		func(): before[0] = host.global_rotation)
	# Share of the remaining gap this tick closed.
	return (host.global_rotation - before[0]) / (PI / 2.0 - before[0])


func test_track_to_eases_for_the_whole_tick():
	var one := _track_to_turn(T)
	var two := _track_to_turn(T * 2.0)
	assert_almost_eq(one, 1.0 * T, 0.001, "eases tracking_speed x tick of the gap (2.0: x physics step)")
	assert_almost_eq(two, one * 2.0, 0.001, "a tick twice as long eases twice as far")


# --- Edit Object > Track To, Turn About Up: at most turn_rate deg/s ---

func _edit_object_turn(tick: float) -> float:
	var host := Node3D.new()
	add_child_autofree(host)
	var rt := _runtime(host)
	var before := [0.0]
	_run_one_tick(rt, {"name": "face", "category": "Executor", "brick_type": "Edit Object",
		"properties": {"operation": "Track To", "target_mode": "Position", "target_position": Vector3(10, 0, 0),
			"track_turn": "Turn About Up", "turn_rate": 90.0}}, tick,
		func(): before[0] = host.global_rotation.y)
	return absf(rad_to_deg(host.global_rotation.y - before[0]))


func test_edit_object_turn_rate_is_per_second():
	var one := _edit_object_turn(T)
	var two := _edit_object_turn(T * 2.0)
	assert_almost_eq(one, 90.0 * T, 0.01, "turns turn_rate x tick degrees (2.0: turn_rate / physics rate)")
	assert_almost_eq(two, one * 2.0, 0.01, "a tick twice as long turns twice as far")


# --- Path (2D, Continuous): progress advances movement_speed x tick ---

func _path_distance(tick: float) -> float:
	var root := Node2D.new()
	add_child_autofree(root)
	var path := Path2D.new()
	path.name = "Track"
	path.curve = Curve2D.new()
	path.curve.add_point(Vector2.ZERO)
	path.curve.add_point(Vector2(1000, 0))
	root.add_child(path)
	var host := Node2D.new()
	root.add_child(host)
	var rt := _runtime(host)
	var before := [0.0]
	_run_one_tick(rt, {"name": "ride", "category": "Executor", "brick_type": "Path",
		"properties": {"path_node": "../Track", "movement_speed": 100.0, "loop_mode": "Clamp"}}, tick,
		func(): before[0] = host.global_position.x)
	return host.global_position.x - before[0]


func test_path_advances_for_the_whole_tick():
	var one := _path_distance(T)
	var two := _path_distance(T * 2.0)
	assert_almost_eq(one, 100.0 * T, 0.01, "moves speed x tick along the path (2.0: x physics step)")
	assert_almost_eq(two, one * 2.0, 0.01, "a tick twice as long moves twice as far")


# --- Servo (3D, Force, character): steering changes velocity by max_force x tick ---

func _servo_speed(tick: float) -> float:
	var root := Node3D.new()
	add_child_autofree(root)
	var body := CharacterBody3D.new()
	body.motion_mode = CharacterBody3D.MOTION_MODE_FLOATING
	root.add_child(body)
	var goal := Node3D.new()
	goal.name = "Goal"
	goal.position = Vector3(100, 0, 0)
	root.add_child(goal)
	var rt := _runtime(body)
	var before := [0.0]
	_run_one_tick(rt, {"name": "seek", "category": "Executor", "brick_type": "Servo",
		"properties": {"behavior_type": "Seek", "physics_mode": "Force", "target_object": "Goal",
			"max_force": 2.0, "max_speed": 100.0}}, tick,
		func(): before[0] = body.velocity.length())
	return body.velocity.length() - before[0]


func test_servo_force_steers_for_the_whole_tick():
	var one := _servo_speed(T)
	var two := _servo_speed(T * 2.0)
	assert_almost_eq(one, 2.0 * T, 0.001, "gains max_force x tick of speed (2.0: x physics step)")
	assert_almost_eq(two, one * 2.0, 0.001, "a tick twice as long gains twice the speed")


# --- SpringArm3D smoothing (Location): follows smoothing_speed x tick of the way ---

func _arm_follow(tick: float) -> float:
	var rig := Node3D.new()
	add_child_autofree(rig)
	var arm := SpringArm3D.new()
	arm.collision_mask = 0
	rig.add_child(arm)
	var rt := _runtime(arm)
	var brick := {"name": "arm", "category": "Executor", "brick_type": "SpringArm3D",
		"properties": {"spring_length": 0.0, "collision_mask": 0, "enable_smoothing": true,
			"smoothing_mode": "Location", "smoothing_speed": 1.0, "auto_top_level": true}}
	_run_one_tick(rt, brick, tick, func(): rig.global_position = Vector3(10, 0, 0))
	return arm.global_position.x


func test_springarm_smoothing_follows_for_the_whole_tick():
	var one := _arm_follow(T)
	var two := _arm_follow(T * 2.0)
	assert_almost_eq(one, 10.0 * T, 0.01, "follows smoothing_speed x tick of the gap (2.0: x physics step)")
	assert_almost_eq(two, one * 2.0, 0.01, "a tick twice as long follows twice as far")


# --- Mouse Look, right stick: turns gamepad_look_speed deg/s ---

func _stick(x: float) -> void:
	for pair in [[JOY_AXIS_RIGHT_X, x], [JOY_AXIS_RIGHT_Y, 0.0]]:
		var e := InputEventJoypadMotion.new()
		e.device = 0
		e.axis = pair[0]
		e.axis_value = pair[1]
		Input.parse_input_event(e)


func _stick_turn(tick: float) -> float:
	var yaw := Node3D.new()
	add_child_autofree(yaw)
	var rt := _runtime(yaw)
	var before := [0.0]
	_run_one_tick(rt, {"name": "look", "category": "Executor", "brick_type": "Mouse", "properties": {
		"mode": "Mouse Look", "activation": "Always", "capture_mouse": false, "min_pitch": -60.0, "max_pitch": 60.0}},
		tick, func(): before[0] = yaw.rotation.y)
	return absf(rad_to_deg(yaw.rotation.y - before[0]))


func test_gamepad_look_turns_for_the_whole_tick():
	_stick(1.0)
	await get_tree().process_frame   # injected input applies on the next frame
	await get_tree().physics_frame
	var one := _stick_turn(T)
	var two := _stick_turn(T * 2.0)
	_stick(0.0)
	await get_tree().process_frame
	assert_gt(one, 0.0, "the right stick turns the view")
	assert_almost_eq(two, one * 2.0, 0.01, "a tick twice as long turns twice as far (2.0: the same)")


# --- Movement listener: speed from position change is distance / tick ---

## True when a Node3D moving 1 m per tick of T reads faster than the threshold.
func _moving_faster_than(threshold: float) -> bool:
	var host := Node3D.new()
	add_child_autofree(host)
	var rt := _runtime(host)
	var listener := {"name": "moving", "category": "Listener", "brick_type": "Movement",
		"properties": {"detection_mode": "Velocity", "comparison": "Greater", "threshold": threshold}}
	rt.evaluate_listener(listener)   # first sample
	_set_tick(rt, T)
	host.position.x += 1.0
	return rt.evaluate_listener(listener)


func test_movement_listener_reads_speed_per_tick():
	assert_true(_moving_faster_than(9.0), "1 m in a 0.1 s tick reads 10 m/s: above 9")
	assert_false(_moving_faster_than(11.0), "and not above 11 (2.0 divided by the physics step: 120 m/s)")
