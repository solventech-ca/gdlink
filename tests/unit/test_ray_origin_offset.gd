extends GutTest

# N17 (Ray origin offset) found while building a 3D creature game: a creature rolling over a corner has its origin inside the wall, so a
# ray starting there sees nothing. origin_offset starts the ray from the body's centre (or an eye, a head).
# Spec: docs/specifications/listeners/ray_listener.md "Origin offset".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _ray_hits(host: Node, props: Dictionary) -> bool:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	host.add_child(runtime)
	var listener := {"name": "ray", "category": "Listener", "brick_type": "Ray", "properties": props}
	return runtime.evaluate_listener(listener)

func _box(parent: Node, size: Vector3, pos: Vector3) -> void:
	var b := StaticBody3D.new()
	var s := CollisionShape3D.new()
	s.shape = BoxShape3D.new()
	s.shape.size = size
	b.add_child(s)
	b.position = pos
	parent.add_child(b)

func test_3d_origin_inside_a_wall_misses_offset_hits():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(2, 2, 2), Vector3(0, 0, 0))   # the host's origin is inside this box
	var host := Node3D.new()
	root.add_child(host)
	host.position = Vector3(0, 0.95, 0)              # 5 cm below the top face
	await get_tree().physics_frame
	var plain := {"axis": "-Y", "range": 0.5, "target_type": "Any"}
	assert_false(_ray_hits(host, plain), "a ray that starts inside geometry sees nothing (the corner case)")
	var offset := plain.merged({"origin_offset": Vector3(0, 0.2, 0)})
	assert_true(_ray_hits(host, offset), "starting 0.2 m up (body centre) it hits the surface below")

func test_3d_offset_world_vs_local():
	var root := Node3D.new()
	add_child_autofree(root)
	_box(root, Vector3(2, 0.2, 2), Vector3(0, -0.1, 0))   # floor, top at y = 0
	var host := Node3D.new()
	root.add_child(host)
	host.position = Vector3(0, -0.05, 0)                 # origin just inside the floor
	host.rotation_degrees = Vector3(0, 0, 90)            # local +Y now points along world -X
	await get_tree().physics_frame
	assert_true(_ray_hits(host, {"axis": "-Y", "range": 0.5, "use_local_space": false, "origin_offset": Vector3(0, 0.2, 0), "target_type": "Any"}),
		"World: the offset lifts the start 0.2 m straight up, the ray goes down onto the floor")
	assert_false(_ray_hits(host, {"axis": "-Y", "range": 0.5, "use_local_space": true, "origin_offset": Vector3(0, 0.2, 0), "target_type": "Any"}),
		"Local: the same offset follows the host's rotation (sideways), so the start stays inside the floor")
