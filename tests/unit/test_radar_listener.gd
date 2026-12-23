extends "res://addons/gut/test.gd"
## Radar listener (2.0.1): collision mask, result limit, distance when nothing is in range, signed angle.
## A 3D host looks along +Z with a 90 degree cone and 20 m range; targets are StaticBody3D spheres.

const BrickFactory = preload("res://addons/gdlink/editor/bricks/brick_factory.gd")


func _fixture() -> Dictionary:
	var host := Node3D.new()
	host.name = "RadarHost"
	var runtime := Node.new()
	runtime.name = "GDLinkRuntime"
	var manager = ClassDB.instantiate("LogicBrickManager")
	var radar = ClassDB.instantiate("RadarListener")
	add_child(host)
	host.add_child(runtime)
	runtime.add_child(manager)
	manager.add_child(radar)
	for prop in ["expose_count_var", "expose_closest_var", "expose_distance_var", "expose_angle_var"]:
		radar.call("set_property", prop, "radar_" + prop.trim_prefix("expose_").trim_suffix("_var"))
	radar.call("set_property", "require_line_of_sight", false)
	return {"host": host, "radar": radar}


func _target(fx: Dictionary, target_name: String, at: Vector3, layer: int = 1) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.name = target_name
	body.collision_layer = layer
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.5
	shape.shape = sphere
	body.add_child(shape)
	fx["host"].add_child(body)
	body.position = at
	return body


func _var(fx: Dictionary, name: String):
	return fx["host"].get_meta("local_variables", {}).get(name)


func test_new_properties_keep_2_0_behaviour_by_default():
	var props: Dictionary = BrickFactory.new()._get_brick_config("Listener", "Radar")["properties"]
	assert_eq(int(props["collision_mask"]["default"]), 0xFFFFFFFF, "Default mask must see every layer")
	assert_eq(int(props["max_results"]["default"]), 64, "Default result limit stays 64")
	assert_false(props["signed_angle"]["default"], "Signed angle is opt-in")


func test_nothing_in_range_reports_the_range_not_zero():
	var fx := _fixture()
	await wait_physics_frames(2)
	assert_false(fx["radar"].call("evaluate"), "Nothing in range: inactive")
	assert_eq(int(_var(fx, "radar_count")), 0)
	assert_eq(float(_var(fx, "radar_distance")), 20.0, "Empty radar reports its range, so 'closer than X' stays false")
	fx["host"].free()


func test_collision_mask_hides_other_layers():
	var fx := _fixture()
	_target(fx, "OnLayer2", Vector3(0, 0, 5), 2)
	await wait_physics_frames(2)
	assert_true(fx["radar"].call("evaluate"), "Default mask sees layer 2")
	fx["radar"].call("set_property", "collision_mask", 1)
	assert_false(fx["radar"].call("evaluate"), "Mask 1 must not see a body on layer 2")
	assert_eq(int(_var(fx, "radar_count")), 0)
	fx["host"].free()


func test_max_results_limits_the_query():
	var fx := _fixture()
	for i in 5:
		_target(fx, "T%d" % i, Vector3(i - 2, 0, 6))
	await wait_physics_frames(2)
	fx["radar"].call("evaluate")
	assert_eq(int(_var(fx, "radar_count")), 5, "All five targets seen with the default limit")
	fx["radar"].call("set_property", "max_results", 2)
	fx["radar"].call("evaluate")
	assert_eq(int(_var(fx, "radar_count")), 2, "max_results caps the colliders checked")
	fx["host"].free()


func test_signed_angle_tells_left_from_right():
	var fx := _fixture()
	# Looking along +Z with +Y up, +X is to the left (counter-clockwise) and -X to the right.
	var left := _target(fx, "Left", Vector3(3, 0, 6))
	await wait_physics_frames(2)
	fx["radar"].call("evaluate")
	var unsigned_angle := float(_var(fx, "radar_angle"))
	assert_gt(unsigned_angle, 0.0, "Unsigned angle is positive")
	fx["radar"].call("set_property", "signed_angle", true)
	fx["radar"].call("evaluate")
	assert_almost_eq(float(_var(fx, "radar_angle")), unsigned_angle, 0.01, "Left of the axis stays positive")
	left.position = Vector3(-3, 0, 6)
	await wait_physics_frames(2)
	fx["radar"].call("evaluate")
	assert_almost_eq(float(_var(fx, "radar_angle")), -unsigned_angle, 0.01, "Right of the axis is negative")
	fx["host"].free()


func test_2d_signed_angle_and_mask():
	var host := Node2D.new()
	host.name = "Radar2DHost"
	var runtime := Node.new()
	runtime.name = "GDLinkRuntime"
	var manager = ClassDB.instantiate("LogicBrickManager")
	var radar = ClassDB.instantiate("RadarListener")
	add_child(host)
	host.add_child(runtime)
	runtime.add_child(manager)
	manager.add_child(radar)
	radar.call("set_property", "axis", "+X")
	radar.call("set_property", "distance", 200.0)
	radar.call("set_property", "require_line_of_sight", false)
	radar.call("set_property", "expose_count_var", "radar_count")
	radar.call("set_property", "expose_angle_var", "radar_angle")
	radar.call("set_property", "signed_angle", true)
	var body := StaticBody2D.new()
	body.collision_layer = 4
	var shape := CollisionShape2D.new()
	var circle := CircleShape2D.new()
	circle.radius = 5.0
	shape.shape = circle
	body.add_child(shape)
	host.add_child(body)
	# Facing +X on screen (y points down): up the screen (negative y) is to the left.
	body.position = Vector2(60, -30)
	await wait_physics_frames(2)
	radar.call("evaluate")
	var vars: Dictionary = host.get_meta("local_variables", {})
	assert_eq(int(vars.get("radar_count")), 1)
	assert_gt(float(vars.get("radar_angle")), 0.0, "Up the screen while facing +X is left: positive")
	body.position = Vector2(60, 30)
	await wait_physics_frames(2)
	radar.call("evaluate")
	assert_lt(float(host.get_meta("local_variables", {}).get("radar_angle")), 0.0, "Down the screen is right: negative")
	radar.call("set_property", "collision_mask", 1)
	assert_false(radar.call("evaluate"), "Mask 1 must not see a body on layer 3")
	host.free()
