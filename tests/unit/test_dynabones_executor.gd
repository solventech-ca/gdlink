extends GutTest

# DynaBones executor (wiggle / spring / dynamic bones for a single bone or a chain, with collisions). A skeleton with a fixed Base bone and a chain of bones pointing along a direction is built in
# code; joint and tip positions are read in skeleton_updated (the modifier's result only lives in the bone poses
# during the skeleton update). Spec: docs/specifications/executors/dynabones_executor.md.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const SEG := 0.1

var _joints := []   # world positions of the chain's joints then the tip, from the last skeleton update

func _bone_basis(dir: Vector3) -> Basis:
	var y := dir.normalized()
	var x := Vector3.FORWARD.cross(y) if absf(y.dot(Vector3.FORWARD)) < 0.9 else Vector3.RIGHT.cross(y)
	x = x.normalized()
	return Basis(x, y, x.cross(y).normalized())

# Returns [root, host, skeleton, runtime]. Chain bones C0..C(n-1) start at the Base bone and point along dir.
func _rig(dir: Vector3, count: int) -> Array:
	var root := Node3D.new()
	add_child_autofree(root)
	var host := Node3D.new()
	host.name = "Critter"
	root.add_child(host)
	var sk := Skeleton3D.new()
	host.add_child(sk)
	var base := sk.add_bone("Base")
	var parent := base
	for i in count:
		var b := sk.add_bone("C%d" % i)
		sk.set_bone_parent(b, parent)
		sk.set_bone_rest(b, Transform3D(_bone_basis(dir), Vector3.ZERO) if i == 0 else Transform3D(Basis(), Vector3(0, SEG, 0)))
		parent = b
	sk.reset_bone_poses()
	sk.skeleton_updated.connect(func():
		_joints.clear()
		for i in count:
			_joints.append(sk.global_transform * sk.get_bone_global_pose(sk.find_bone("C%d" % i)).origin)
		_joints.append(sk.global_transform * (sk.get_bone_global_pose(sk.find_bone("C%d" % (count - 1))) * Vector3(0, SEG, 0))))
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	return [root, host, sk, runtime]

func _run(runtime: GDLinkRuntimeCompat, props: Dictionary, brick_name := "tail") -> void:
	runtime.execute_executor({"name": brick_name, "category": "Executor", "brick_type": "DynaBones", "properties": props})

func _frames(n: int) -> void:
	for f in n:
		await get_tree().process_frame

func _floor(root: Node3D, top: float) -> void:
	var floor := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = Vector3(4, 0.2, 4)
	floor.add_child(shape)
	floor.position = Vector3(0, top - 0.1, 0)
	root.add_child(floor)

# The eye-stalk case: one bone pointing up; the body jerks sideways - the tip lags, overshoots, then settles.
func test_single_bone_lags_overshoots_and_settles():
	var c := _rig(Vector3.UP, 1)
	var host: Node3D = c[1]
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "stiffness": 0.15, "drag": 0.04, "collide": false})
	await _frames(10)
	host.position.x += 0.2
	var lag := 0.0
	var over := 0.0
	for f in 90:
		await get_tree().process_frame
		var dx: float = _joints[1].x - _joints[0].x
		lag = minf(lag, dx)
		over = maxf(over, dx)
	await _frames(300)
	var settled: float = rad_to_deg((_joints[1] - _joints[0]).angle_to(Vector3.UP))
	gut.p("single bone: lag %.3f m, overshoot %.3f m, %.2f deg off rest after settling" % [lag, over, settled])
	assert_lt(lag, -0.01, "tip lags behind the move")
	assert_gt(over, 0.002, "then swings past the rest pose")
	assert_lt(settled, 1.0, "and settles back on the pose")

func test_chain_hangs_under_gravity_with_exact_lengths():
	var c := _rig(Vector3.RIGHT, 5)
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "end_bone": "C4", "stiffness": 0.0, "drag": 0.05, "gravity": 9.8, "collide": false})
	await _frames(240)
	var worst := 0.0
	for i in 5: worst = maxf(worst, absf(_joints[i].distance_to(_joints[i + 1]) - SEG))
	gut.p("hanging chain: tip y %.3f, worst segment length error %.5f m" % [_joints[5].y, worst])
	assert_lt(_joints[5].y, -0.35, "a limp chain hangs down")
	assert_lt(worst, 0.001, "segments keep their length")

func test_stiffness_one_holds_the_pose():
	var c := _rig(Vector3.RIGHT, 5)
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "end_bone": "C4", "stiffness": 1.0, "gravity": 9.8, "collide": false})
	await _frames(120)
	gut.p("rigid chain: tip %s" % str(_joints[5]))
	assert_almost_eq(_joints[5].y, 0.0, 0.002, "stiffness 1 stays on the animated pose")

# A 3 m whip: only Stiffness 0 to 0.01 felt like a whip, 0.08 was a fishing rod. Length Scaled (on by default)
# divides the pull by length^2 on chains over 1 m, so the long chain sags like a whip at 0.08; a 0.5 m chain is the same
# with it on or off.
func _tip_sag(count: int, length_scaled: bool) -> float:
	var c := _rig(Vector3.RIGHT, count)
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "end_bone": "C%d" % (count - 1), "stiffness": 0.08, "drag": 0.05,
		"gravity": 9.8, "collide": false, "length_scaled": length_scaled})
	await _frames(240)
	var sag: float = -_joints[count].y
	c[0].free()
	return sag

func test_length_scaled_stiffness_softens_long_chains_only():
	var long_off: float = await _tip_sag(30, false)
	var long_on: float = await _tip_sag(30, true)
	var short_off: float = await _tip_sag(5, false)
	var short_on: float = await _tip_sag(5, true)
	gut.p("tip sag at Stiffness 0.08: 3 m chain %.3f m (scaled off) vs %.3f m (on); 0.5 m chain %.4f vs %.4f m" % [long_off, long_on, short_off, short_on])
	assert_gt(long_on, long_off * 2.0, "the 3 m chain sags much more with Length Scaled - whip-like at 0.08")
	assert_almost_eq(short_on, short_off, 0.0005, "a chain under 1 m is unchanged")

# DynaBones follow gravity, including gravity changed during the game. Gravity Mode Game follows the creature's Gravity brick, else the world's gravity.
func _game_gravity_tip(setup: Callable, scale := 1.0) -> Vector3:
	var c := _rig(Vector3.RIGHT, 5)
	setup.call(c[1])
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "end_bone": "C4", "stiffness": 0.0, "drag": 0.05,
		"gravity_mode": "Game", "gravity_scale": scale, "collide": false})
	await _frames(240)
	var tip: Vector3 = _joints[5] - _joints[0]
	c[0].free()
	return tip

func test_gravity_mode_game_follows_the_game():
	var space := get_tree().root.world_3d.space
	var world_down: Vector3 = await _game_gravity_tip(func(_h): pass)
	var brick_side: Vector3 = await _game_gravity_tip(func(h: Node3D):
		h.set_meta("_gravity_state", {"mode": "Directional", "vector": Vector3(0, 0, 1), "strength": 9.8, "active": true}))
	PhysicsServer3D.area_set_param(space, PhysicsServer3D.AREA_PARAM_GRAVITY_VECTOR, Vector3(0, 0, -1))
	var world_switched: Vector3 = await _game_gravity_tip(func(_h): pass)
	PhysicsServer3D.area_set_param(space, PhysicsServer3D.AREA_PARAM_GRAVITY_VECTOR, Vector3(0, -1, 0))
	var weightless: Vector3 = await _game_gravity_tip(func(_h): pass, 0.0)
	gut.p("Game gravity, tip from root: world %s, Gravity brick +Z %s, world switched to -Z %s, scale 0 %s" % [world_down.snapped(Vector3.ONE * 0.01), brick_side.snapped(Vector3.ONE * 0.01), world_switched.snapped(Vector3.ONE * 0.01), weightless.snapped(Vector3.ONE * 0.01)])
	assert_lt(world_down.y, -0.35, "hangs down with the world's gravity")
	assert_gt(brick_side.z, 0.35, "hangs the way the creature's Gravity brick points")
	assert_lt(world_switched.z, -0.35, "follows the world's gravity when the game changes it")
	assert_almost_eq(weightless.y, 0.0, 0.01, "Gravity Scale 0 = weightless")

func _lowest_on_floor(collide: bool) -> float:
	var c := _rig(Vector3.RIGHT, 5)
	_floor(c[0], -0.2)
	await get_tree().physics_frame
	_run(c[3], {"operation": "Set Params", "root_bone": "C0", "end_bone": "C4", "stiffness": 0.0, "drag": 0.05, "gravity": 9.8, "collide": collide, "radius": 0.02})
	var low := 1e9
	for f in 240:
		await get_tree().process_frame
		for p in _joints: low = minf(low, p.y)
	c[0].free()
	return low

func test_chain_collides_with_the_floor():
	var off: float = await _lowest_on_floor(false)
	var on: float = await _lowest_on_floor(true)
	gut.p("floor top at -0.20: lowest part without collisions %.3f m, with %.3f m" % [off, on])
	assert_lt(off, -0.3, "scenario check: without collisions it falls through")
	assert_gt(on, -0.2 + 0.02 - 0.005, "with collisions it rests on the floor (radius 0.02)")

func test_impulse_wind_disable_enable_reset_and_missing_bones():
	var c := _rig(Vector3.UP, 3)
	var host: Node3D = c[1]
	var rest := {"operation": "Set Params", "root_bone": "C0", "end_bone": "C2", "stiffness": 0.2, "drag": 0.1, "collide": false}
	_run(c[3], rest)
	await _frames(10)
	# The tip can spring back between two slow render frames. Sample the same ten 60 Hz steps on every host.
	var sk: Skeleton3D = c[2]
	var previous_mode := sk.modifier_callback_mode_process
	sk.modifier_callback_mode_process = Skeleton3D.MODIFIER_CALLBACK_MODE_PROCESS_MANUAL
	_run(c[3], {"operation": "Impulse", "root_bone": "C0", "end_bone": "C2", "impulse": Vector3(2, 0, 0)}, "tail")
	var kicked := 0.0
	var speed := 0.0
	for f in 10:
		sk.advance(1.0 / 60.0)
		await get_tree().process_frame
		kicked = maxf(kicked, _joints[3].x)
		speed = maxf(speed, float(host.get_meta("local_variables", {}).get("dyna_tip_speed", 0.0)))
	sk.modifier_callback_mode_process = previous_mode
	gut.p("Impulse peak over ten 60 Hz steps: %.4f m, %.4f m/s" % [kicked, speed])
	assert_gt(kicked, 0.02, "Impulse kicks the tip")
	assert_gt(speed, 0.3, "dyna_tip_speed exposes the tip speed")
	_run(c[3], {"operation": "Disable", "root_bone": "C0", "end_bone": "C2"})
	await _frames(2)
	# Nothing modifies the skeleton any more, so skeleton_updated stops firing: read the pose it shows directly.
	var shown := sk.global_transform * (sk.get_bone_global_pose(sk.find_bone("C2")) * Vector3(0, SEG, 0))
	assert_almost_eq(shown.x, 0.0, 0.001, "Disable returns the animated pose")
	_run(c[3], {"operation": "Enable", "root_bone": "C0", "end_bone": "C2"})
	var blown := 0.0
	for f in 40:
		_run(c[3], {"operation": "Wind", "root_bone": "C0", "end_bone": "C2", "wind": Vector3(60, 0, 0)})
		await get_tree().process_frame
		blown = maxf(blown, _joints[3].x)
	assert_gt(blown, 0.02, "Wind pushes while held")
	_run(c[3], {"operation": "Reset", "root_bone": "C0", "end_bone": "C2"})
	await _frames(2)
	# Back exactly on the pose there is nothing left to write, so skeleton_updated may not fire: read the pose shown.
	shown = sk.global_transform * (sk.get_bone_global_pose(sk.find_bone("C2")) * Vector3(0, SEG, 0))
	assert_almost_eq(shown.x, 0.0, 0.002, "Reset snaps to the animated pose (and clears the wind)")
	var lone := Node3D.new()
	add_child_autofree(lone)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	lone.add_child(rt)
	_run(rt, {"operation": "Set Params", "root_bone": "C0"}, "lonely")
	var found := 0
	for err in get_errors():
		if str(err.code).contains("DynaBones") or str(err.rationale).contains("DynaBones"):
			found += 1
			err.handled = true
	assert_eq(found, 1, "one warning (debug builds) without a skeleton")

# A whip-like chain test: 12 bones x 0.06 m from a handle; the handle node turns
# +60 deg, then fast to -60 deg, then stops (an eased Transform3D would drive it in a scene); a thin post (r 0.03) stands
# in the tip's path. The chain must follow through, slide round the post (never stick on it or pass through it),
# keep its lengths, and settle once the handle stops.
func _ease(t: float) -> float:
	return t * t * (3.0 - 2.0 * t)

func test_whip_sweeps_round_a_post_and_settles():
	var root := Node3D.new()
	add_child_autofree(root)
	var post := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = CylinderShape3D.new()
	shape.shape.radius = 0.03
	shape.shape.height = 2.0
	post.add_child(shape)
	post.position = Vector3(0.45, 0, 0.45)
	root.add_child(post)
	var handle := Node3D.new()
	root.add_child(handle)
	var sk := Skeleton3D.new()
	handle.add_child(sk)
	var parent := sk.add_bone("Handle")
	for i in 12:
		var b := sk.add_bone("W%d" % i)
		sk.set_bone_parent(b, parent)
		sk.set_bone_rest(b, Transform3D(Basis(Vector3.RIGHT, PI * 0.5), Vector3(0, 0, 0.08)) if i == 0 else Transform3D(Basis(), Vector3(0, 0.06, 0)))
		parent = b
	sk.reset_bone_poses()
	var joints := []
	sk.skeleton_updated.connect(func():
		joints.clear()
		for i in 12:
			joints.append(sk.global_transform * sk.get_bone_global_pose(sk.find_bone("W%d" % i)).origin)
		joints.append(sk.global_transform * (sk.get_bone_global_pose(sk.find_bone("W11")) * Vector3(0, 0.06, 0))))
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	handle.add_child(rt)
	_run(rt, {"operation": "Set Params", "root_bone": "W0", "end_bone": "W11", "stiffness": 0.08, "drag": 0.06,
		"collide": true, "radius": 0.012, "substeps": 8, "expose_prefix": "whip"})
	await get_tree().process_frame
	var t := 0.0
	var peak := 0.0
	var lag := 0.0
	var into_post := 0.0
	var seg_into := 0.0
	var len_err := 0.0
	var settled_speed := -1.0
	while t < 3.0:
		await get_tree().process_frame
		t += get_process_delta_time()
		var a := 60.0 * _ease(t / 0.6) if t < 0.6 else (60.0 - 120.0 * _ease((t - 0.6) / 0.4) if t < 1.0 else -60.0)
		handle.rotation_degrees.y = a
		var speed := float(handle.get_meta("local_variables", {}).get("whip_tip_speed", 0.0))
		if t < 1.2: peak = maxf(peak, speed)
		if t > 2.5 and settled_speed < 0.0: settled_speed = speed
		if joints.size() == 13:
			for i in 12: len_err = maxf(len_err, absf(joints[i].distance_to(joints[i + 1]) - 0.06))
			for p in joints: into_post = maxf(into_post, 0.042 - Vector2(p.x - 0.45, p.z - 0.45).length())
			# Along the bones too (a chain must wrap around a pole, not pass through it): a bone straddling the
			# post with a joint on each side is a pass-through the joint check alone cannot see.
			for i in 12:
				for sidx in range(1, 6):
					var q: Vector3 = joints[i].lerp(joints[i + 1], sidx / 6.0)
					seg_into = maxf(seg_into, 0.03 - Vector2(q.x - 0.45, q.z - 0.45).length())
			lag = maxf(lag, rad_to_deg(absf(Vector2(sin(deg_to_rad(a)), cos(deg_to_rad(a))).angle_to(Vector2(joints[12].x, joints[12].z)))))
	gut.p("whip: tip peak %.1f m/s, lag up to %.0f deg, deepest into the post %.4f m (along the bones %.4f m), segment error %.5f m, tip speed 1.5 s after stopping %.3f m/s" % [peak, lag, into_post, seg_into, len_err, settled_speed])
	assert_gt(lag, 15.0, "the tip follows through behind the handle")
	assert_lt(peak, 60.0, "no runaway particle (a joint stuck on the post read 200 m/s)")
	assert_lt(into_post, 0.01, "slides round the post, never through it (Substeps 8; joint sphere radius 0.012)")
	assert_lt(seg_into, 0.01, "no bone passes through the post between its joints")
	assert_lt(len_err, 0.001, "bones keep their length")
	assert_lt(settled_speed, 0.1, "settles once the handle stops")
	root.free()
