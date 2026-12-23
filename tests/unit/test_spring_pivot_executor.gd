extends GutTest

# Spring Pivot executor (leaves that bend under a landing and lift for a body crawling
# underneath). A 1 m leaf (AnimatableBody3D) hinged at its stem 0.5 m up, growing along -Z, is built in code; a
# "player" CharacterBody3D is placed on it or under it. Spec: docs/specifications/executors/spring_pivot_executor.md.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

# Returns [leaf, runtime, body].
func _scene() -> Array:
	var root := Node3D.new()
	add_child_autofree(root)
	var leaf := AnimatableBody3D.new()
	leaf.name = "Leaf"
	leaf.position = Vector3(0, 0.5, 0)
	root.add_child(leaf)
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = Vector3(0.6, 0.02, 1.0)
	shape.position = Vector3(0, -0.01, -0.5)
	leaf.add_child(shape)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	leaf.add_child(runtime)
	var body := CharacterBody3D.new()
	body.name = "Bug"
	body.add_to_group("player")
	root.add_child(body)
	return [leaf, runtime, body]

func _sim(runtime: GDLinkRuntimeCompat, extra := {}) -> void:
	runtime.execute_executor({"name": "pivot", "category": "Executor", "brick_type": "Spring Pivot",
		"properties": {"operation": "Simulate", "length": 1.0, "width": 0.6, "body_height": 0.2}.merged(extra, true)})

func _bend(leaf: Node3D) -> float:
	return float(leaf.get_meta("local_variables", {}).get("pivot_bend", 0.0))

func _loaded(leaf: Node3D) -> int:
	return int(leaf.get_meta("local_variables", {}).get("pivot_loaded", 0))

# The world point on the leaf's top surface (surface height 0) straight over/under horizontal `world_x_z`, taken
# from the leaf's real pose rather than from the executor's own maths.
func _surface_point(leaf: Node3D, x: float, z: float) -> Vector3:
	var t := leaf.global_transform
	var o := t.origin
	var n := t.basis.z.cross(t.basis.x)   # length axis -Z x right +X: the top's normal (any length, any sign)
	var y := o.y - (n.x * (x - o.x) + n.z * (z - o.z)) / n.y
	return Vector3(x, y, z)

# Pose the leaf as the executor would at `bend_deg` (rest = its current transform), without simulating.
func _pose(leaf: Node3D, bend_deg: float) -> void:
	var rest := leaf.transform
	leaf.set_meta("_gdlink_spring_pivot", {"rest": rest, "bend": deg_to_rad(bend_deg)})
	leaf.transform = rest * Transform3D(Basis(Vector3(-1, 0, 0), deg_to_rad(bend_deg)), Vector3.ZERO)

func test_landing_kicks_it_down_and_the_weight_holds_it_bent():
	var c := _scene()
	var leaf: Node3D = c[0]
	var runtime: GDLinkRuntimeCompat = c[1]
	var body: CharacterBody3D = c[2]
	body.global_position = Vector3(0, 1.5, -0.9)   # above the tip
	for f in 3:
		_sim(runtime)
		await get_tree().physics_frame
	assert_almost_eq(_bend(leaf), 0.0, 0.01, "nothing on it: at rest")
	body.velocity = Vector3(0, -3.0, 0)   # falling...
	_sim(runtime)
	await get_tree().physics_frame
	body.global_position = Vector3(0, 0.5, -0.9)   # ...and down on the tip
	body.velocity = Vector3.ZERO
	var peak := 0.0
	var crossings := 0
	var last_side := 0
	for f in 120:
		# it stands on the leaf's real surface (from its pose), wherever the leaf has bent to
		body.global_position = _surface_point(leaf, 0.0, -0.9)
		_sim(runtime)
		await get_tree().physics_frame
		peak = maxf(peak, _bend(leaf))
		var side := 1 if _bend(leaf) > 12.0 * 0.9 else -1
		if last_side != 0 and side != last_side: crossings += 1
		last_side = side
	var settled := _bend(leaf)
	gut.p("spring pivot landing: peak %.1f deg, settled %.1f deg, %d swings across the rest bend" % [peak, settled, crossings])
	assert_gt(peak, settled + 5.0, "the landing kicks it past where the weight holds it")
	assert_almost_eq(settled, 12.0 * 0.9, 1.5, "standing at 0.9 of the length: Weight Bend x 0.9")
	assert_gt(crossings, 1, "it wobbles back and forth before settling")
	assert_eq(int(leaf.get_meta("local_variables", {}).get("pivot_loaded", 0)), 1, "one body on it")

func test_a_body_underneath_lifts_it_and_it_springs_back():
	var c := _scene()
	var leaf: Node3D = c[0]
	var runtime: GDLinkRuntimeCompat = c[1]
	var body: CharacterBody3D = c[2]
	body.global_position = Vector3(0, 0.4, -0.5)   # under the middle; its top (0.6) is above the leaf (0.5)
	for f in 10:
		_sim(runtime)
		await get_tree().physics_frame
	var lifted := _bend(leaf)
	var surface_h := _surface_point(leaf, 0.0, -0.5).y
	gut.p("spring pivot lift: %.1f deg, surface over the body at %.3f m (its top 0.6)" % [lifted, surface_h])
	assert_lt(lifted, -5.0, "it lifts")
	assert_gt(surface_h, 0.6, "clear of the body's top")
	assert_true(bool(leaf.get_meta("local_variables", {}).get("pivot_lifted", false)), "pivot_lifted reports it")
	body.global_position = Vector3(3, 0.4, 0)   # gone
	for f in 120:
		_sim(runtime)
		await get_tree().physics_frame
	assert_almost_eq(_bend(leaf), 0.0, 1.0, "springs back to rest once the body has gone")

func test_reset_snaps_it_back():
	var c := _scene()
	var leaf: Node3D = c[0]
	var runtime: GDLinkRuntimeCompat = c[1]
	var rest := leaf.transform
	runtime.execute_executor({"name": "push", "category": "Executor", "brick_type": "Spring Pivot",
		"properties": {"operation": "Push", "push_strength": 200.0}})
	for f in 5:
		_sim(runtime)
		await get_tree().physics_frame
	assert_gt(_bend(leaf), 1.0, "Push kicks it down")
	runtime.execute_executor({"name": "reset", "category": "Executor", "brick_type": "Spring Pivot",
		"properties": {"operation": "Reset"}})
	await get_tree().physics_frame   # an AnimatableBody3D takes its new transform on the physics step
	assert_true(leaf.transform.is_equal_approx(rest), "Reset puts it back at rest")

# Review P1: at a big bend the real surface is -along * tan(bend) below the hinge, not -along * sin(bend).
# A body standing on the real surface of a 2 m leaf bent 35 deg, 1.4 m out, is ON it (the sin model put it 0.18 m
# underneath).
func test_a_body_on_the_real_surface_of_a_steep_bend_stands_on_it():
	var c := _scene()
	var leaf: Node3D = c[0]
	var runtime: GDLinkRuntimeCompat = c[1]
	var body: CharacterBody3D = c[2]
	_pose(leaf, 35.0)
	# The physics server applies the pose in its next step; after one frame that step may not have run yet.
	await get_tree().physics_frame
	await get_tree().physics_frame
	body.global_position = _surface_point(leaf, 0.0, -1.4)
	_sim(runtime, {"length": 2.0, "max_bend": 35.0})
	gut.p("spring pivot steep bend: body at %s, loaded %d" % [body.global_position, _loaded(leaf)])
	assert_eq(_loaded(leaf), 1, "standing on the steeply bent leaf's real surface")

# Review P2: a leaf under a scaled parent senses bodies over its scaled footprint, the same pose its mesh
# and collision use. (A physics-body host has its scale stripped by the physics server, so its footprint and sensing
# stay at 1x together; a plain Node3D host keeps the scale - that is the case tested here.)
func test_a_scaled_leaf_senses_over_its_scaled_length():
	var root := Node3D.new()
	add_child_autofree(root)
	root.scale = Vector3(2, 2, 2)   # the 1 m leaf now reaches 2 m
	var leaf := Node3D.new()
	leaf.name = "Leaf"
	leaf.position = Vector3(0, 0.5, 0)
	root.add_child(leaf)
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	leaf.add_child(runtime)
	var body := Node3D.new()
	body.add_to_group("player")
	add_child_autofree(body)
	for f in 3:
		body.global_position = _surface_point(leaf, 0.0, -1.5)   # 0.75 of its (scaled) length
		_sim(runtime)
		await get_tree().physics_frame
	gut.p("spring pivot scaled: loaded %d, bend %.1f deg, leaf scale %s" % [_loaded(leaf), _bend(leaf), leaf.global_transform.basis.get_scale()])
	assert_eq(_loaded(leaf), 1, "1.5 m out on a leaf scaled to 2 m is on it")
	body.global_position = _surface_point(leaf, 0.0, -2.6)   # past its scaled tip (+ radius)
	_sim(runtime)
	await get_tree().physics_frame
	assert_eq(_loaded(leaf), 0, "past the scaled tip is off it")

# A real CharacterBody3D (collision, gravity, move_and_slide - nothing placed by hand) drops on the tip, rides the
# bending leaf and settles on top of it, never through it.
func test_a_real_character_lands_rides_and_stays_on_top():
	var c := _scene()
	var leaf: Node3D = c[0]
	var runtime: GDLinkRuntimeCompat = c[1]
	var body: CharacterBody3D = c[2]
	var col := CollisionShape3D.new()
	col.shape = CapsuleShape3D.new()
	col.shape.radius = 0.08
	col.shape.height = 0.2
	col.position = Vector3(0, 0.1, 0)   # origin at its feet
	body.add_child(col)
	body.floor_snap_length = 0.2
	body.global_position = Vector3(0, 1.2, -0.8)
	var worst := 1.0
	var landed_at := -1
	for f in 240:
		_sim(runtime)
		await get_tree().physics_frame
		body.velocity.y -= 9.8 * get_physics_process_delta_time()
		body.move_and_slide()
		var gap := body.global_position.y - _surface_point(leaf, body.global_position.x, body.global_position.z).y
		if landed_at < 0 and _loaded(leaf) == 1: landed_at = f
		if landed_at >= 0: worst = minf(worst, gap)
	gut.p("spring pivot real rider: loaded from frame %d, lowest feet-to-surface %.3f m, settled bend %.1f deg, at %s" % [
		landed_at, worst, _bend(leaf), body.global_position])
	assert_gt(landed_at, 0, "it lands on the leaf")
	assert_eq(_loaded(leaf), 1, "and is still on it at the end")
	assert_gt(worst, -0.05, "it never sinks through the bending leaf")
	assert_gt(_bend(leaf), 3.0, "its weight holds the leaf bent")
