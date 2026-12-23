extends GutTest

# Gravity mode Surface: a crawler walks over any surface and only falls under gravity when it jumps. A CharacterBody3D walks
# forward (Motion3D Character, Gravity Relative) at a block: it turns up the near face, over the top, down the far
# face and onto the floor again. Jumping off the wall gives world gravity until it touches something.

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _box(root: Node3D, size: Vector3, pos: Vector3) -> void:
	var b := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = size
	b.add_child(shape)
	b.position = pos
	root.add_child(b)

func _crawler(root: Node3D) -> Array:
	var body := CharacterBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = SphereShape3D.new()
	shape.shape.radius = 0.1
	shape.position = Vector3(0, 0.1, 0)
	body.add_child(shape)
	root.add_child(body)
	var rt: GDLinkRuntimeCompat = RuntimeCompat.new()
	body.add_child(rt)
	return [body, rt]

func _tick(rt: GDLinkRuntimeCompat, forward: bool, extra := {}) -> void:
	rt.execute_executor({"name": "crawl", "category": "Executor", "brick_type": "Gravity",
		"properties": {"mode": "Surface", "vector": Vector3(0, -1, 0), "strength": 9.8, "probe": 0.4}.merged(extra, true)})
	rt.execute_executor({"name": "walk", "category": "Executor", "brick_type": "Motion3D", "properties": {
		"motion_type": "move", "physics_mode": "Character", "surface_mode": "Gravity Relative", "use_local_space": true,
		"align_to_surface": true, "align_time": 0.1, "vector": Vector3(0, 0, 1), "speed": 0.6 if forward else 0.0}})

func _surface(up: Vector3) -> String:
	for pair in [[Vector3.UP, "up"], [Vector3.BACK, "+z"], [Vector3.FORWARD, "-z"], [Vector3.DOWN, "down"]]:
		if up.dot(pair[0]) > 0.8: return pair[1]
	return "turning"

func test_crawls_up_over_and_down_a_block():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(20, 0.2, 20), Vector3(0, -0.1, 0))   # floor
	_box(root, Vector3(2, 0.6, 1), Vector3(0, 0.3, 1.5))     # block: near face z = 1.0, top y = 0.6, far face z = 2.0
	var c := _crawler(root)
	var body: CharacterBody3D = c[0]
	var rt: GDLinkRuntimeCompat = c[1]
	await get_tree().physics_frame
	var seq := []
	var top := 0.0
	for f in 600:   # 10 s at 0.6 m/s
		_tick(rt, true)
		await get_tree().physics_frame
		var s := _surface(body.up_direction)
		if s == "up" and body.global_position.y > 0.3: s = "top"
		if s != "turning" and (seq.is_empty() or seq[-1] != s): seq.append(s)
		top = maxf(top, body.global_position.y)
	gut.p("crawl over a block: %s, highest %.2f m, ends at %s" % [" -> ".join(seq), top, str(body.global_position.snapped(Vector3.ONE * 0.01))])
	assert_eq(seq.slice(0, 5), ["up", "-z", "top", "+z", "up"], "floor -> near face -> top -> far face -> floor")
	assert_gt(top, 0.55, "it reached the top of the 0.6 m block")
	assert_gt(body.global_position.z, 2.0, "and ended beyond it")
	root.free()

func test_jumping_off_a_wall_falls_down():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(20, 0.2, 20), Vector3(0, -0.1, 0))
	_box(root, Vector3(2, 3, 1), Vector3(0, 1.5, 1.5))
	var c := _crawler(root)
	var body: CharacterBody3D = c[0]
	var rt: GDLinkRuntimeCompat = c[1]
	await get_tree().physics_frame
	var f := 0
	while f < 400 and not (body.up_direction.dot(Vector3.FORWARD) > 0.9 and body.global_position.y > 0.8):
		_tick(rt, true)
		await get_tree().physics_frame
		f += 1
	var on_wall := body.up_direction.dot(Vector3.FORWARD) > 0.9
	body.velocity = body.up_direction * 6.0   # jump off the wall (over Jump Off speed, 4 m/s)
	var landed := false
	for g in 180:
		_tick(rt, false)
		await get_tree().physics_frame
		if body.up_direction.dot(Vector3.UP) > 0.95 and body.global_position.y < 0.05:
			landed = true
			break
	gut.p("jump off a wall: was on the wall %s at y %.2f; back on the floor %s at %s" % [on_wall, 0.8, landed, str(body.global_position.snapped(Vector3.ONE * 0.01))])
	assert_true(on_wall, "scenario: it climbed the wall first")
	assert_true(landed, "jumping off a wall falls down to the floor (world gravity in the air) and stands on it")
	root.free()

# Climbing a pole - a creature meeting a thin post climbs it to the
# top without letting go (on a post narrower than the body, nothing is straight below it: the nearest-surface sphere
# query keeps it on). The off-centre approaches (up to 15 cm for a larger creature) are covered by a game-level
# probe; this 10 cm sphere body slides past beyond 6 cm.
func test_climbs_a_thin_pole():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(20, 0.2, 20), Vector3(0, -0.1, 0))
	_box(root, Vector3(0.15, 3, 0.15), Vector3(0.06, 1.5, 1.0))   # a 0.15 m post, 6 cm to the side of the path
	var c := _crawler(root)
	var body: CharacterBody3D = c[0]
	var rt: GDLinkRuntimeCompat = c[1]
	await get_tree().physics_frame
	var top := 0.0
	for f in 360:   # 6 s at 0.6 m/s
		_tick(rt, true)
		await get_tree().physics_frame
		top = maxf(top, body.global_position.y)
	gut.p("thin pole 6 cm off-centre: highest %.2f m, ends at %s" % [top, str(body.global_position.snapped(Vector3.ONE * 0.01))])
	assert_gt(top, 2.5, "climbs the 3 m pole nearly to the top")
	root.free()

# A crawler can hop forward, sideways and back along a surface, or jump off it. A hop (off the wall below Jump Off speed) comes back to the
# wall further along; a strong jump off it falls (test_jumping_off_a_wall_falls_down).
func test_a_moving_jump_on_a_wall_hops_along_it():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(20, 0.2, 20), Vector3(0, -0.1, 0))
	_box(root, Vector3(2, 4, 1), Vector3(0, 2, 1.5))
	var c := _crawler(root)
	var body: CharacterBody3D = c[0]
	var rt: GDLinkRuntimeCompat = c[1]
	await get_tree().physics_frame
	var f := 0
	while f < 400 and not (body.up_direction.dot(Vector3.FORWARD) > 0.9 and body.global_position.y > 0.8):
		_tick(rt, true)
		await get_tree().physics_frame
		f += 1
	var y0 := body.global_position.y
	# A hop: off the wall at 2 m/s, moving up along it. The 9.8 m/s2 pull toward the wall brings it back after
	# 2^2 / (2 x 9.8) = 0.2 m, inside the 0.4 m Probe, so it stays on the wall. (2.0 used 3 m/s: 0.46 m is beyond the
	# Probe and falls by design; it only stayed on the wall because motion then covered half of each logic tick.)
	body.velocity = body.up_direction * 2.0 + Vector3.UP * 0.9
	var fell := false
	for g in 90:
		_tick(rt, false)
		await get_tree().physics_frame
		if body.global_position.y < 0.3: fell = true
	gut.p("hop along a wall: from y %.2f to %.2f, up %s, fell %s" % [y0, body.global_position.y, str(body.up_direction.snapped(Vector3.ONE * 0.01)), fell])
	assert_false(fell, "a hop along the wall does not fall off it")
	assert_gt(body.up_direction.dot(Vector3.FORWARD), 0.9, "still on the wall afterwards")
	assert_gt(body.global_position.y, y0 + 0.2, "and further up it")
	root.free()
