extends "res://addons/gut/test.gd"

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _make_runtime(parent: Node) -> GDLinkRuntimeCompat:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	parent.add_child(runtime)
	return runtime

func test_transform3d_set():
	var node = Node3D.new()
	add_child_autofree(node)
	node.position = Vector3(0, 0, 0)
	node.rotation = Vector3.ZERO
	node.scale = Vector3.ONE
	var runtime = _make_runtime(node)
	
	# Test Absolute
	var props_abs = {
		"operation": "Set",
		"space": "Local",
		
		"enable_loc": true,
		"loc_mode": "Absolute",
		"target_loc": Vector3(10.0, 5.0, -2.0),
		
		"enable_rot": true,
		"rot_mode": "Absolute",
		"target_rot": Vector3(0.0, 90.0, 0.0),
		
		"enable_scale": true,
		"scale_mode": "Absolute",
		"target_scale": Vector3(2.0, 2.0, 2.0)
	}
	runtime.execute_executor({
		"name": "transform3d_abs",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": props_abs
	})
	assert_eq(node.position, Vector3(10, 5, -2), "Absolute Loc Set 3D failed")
	assert_almost_eq(node.rotation.y, deg_to_rad(90.0), 0.001, "Absolute Rot Set 3D failed")
	assert_eq(node.scale, Vector3(2, 2, 2), "Absolute Scale Set 3D failed")
	
	# Test Relative
	var props_rel = {
		"operation": "Set",
		"space": "Local",
		
		"enable_loc": true,
		"loc_mode": "Relative",
		"target_loc": Vector3(1.0, 1.0, 1.0),
		
		"enable_rot": true,
		"rot_mode": "Relative",
		"target_rot": Vector3(0.0, 90.0, 0.0),
		
		"enable_scale": true,
		"scale_mode": "Relative",
		"target_scale": Vector3(2.0, 2.0, 2.0)
	}
	runtime.execute_executor({
		"name": "transform3d_rel",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": props_rel
	})
	assert_eq(node.position, Vector3(11, 6, -1), "Relative Loc Set 3D failed")
	assert_almost_eq(node.rotation.y, deg_to_rad(180.0), 0.001, "Relative Rot Set 3D failed")
	assert_eq(node.scale, Vector3(4, 4, 4), "Relative Scale Set 3D failed")

func test_transform3d_animate():
	var node = Node3D.new()
	add_child_autofree(node)
	node.position = Vector3(0, 0, 0)
	node.rotation = Vector3.ZERO
	node.scale = Vector3.ONE
	var runtime = _make_runtime(node)
	
	var props = {
		"operation": "Animate",
		"duration": 0.1,
		"space": "Local",
		
		"enable_loc": true,
		"loc_mode": "Absolute",
		"target_loc": Vector3(10.0, 0.0, 0.0),
		
		"enable_rot": true,
		"rot_mode": "Absolute",
		"target_rot": Vector3(90.0, 0.0, 0.0)
	}
	
	# Use self as tween_manager
	runtime.execute_executor({
		"name": "transform3d_anim",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": props
	})
	
	await wait_seconds(0.15)
	
	assert_eq(node.position, Vector3(10, 0, 0), "Animate Loc 3D failed to reach target")
	assert_almost_eq(node.rotation.x, deg_to_rad(90.0), 0.001, "Animate Rot 3D failed to reach target")
func test_transform3d_axis_isolation():
	var node = Node3D.new()
	add_child_autofree(node)
	node.position = Vector3(10, 10, 10)
	node.scale = Vector3(2, 2, 2)
	var runtime = _make_runtime(node)
	
	var props = {
		"operation": "Set",
		"space": "Local",
		
		"enable_loc": true,
		"loc_mode": "Absolute",
		"loc_axes": "X,Z",
		"target_loc": Vector3(100.0, 50.0, -100.0),
		
		"enable_scale": true,
		"scale_mode": "Absolute",
		"scale_axes": "Y",
		"target_scale": Vector3(5.0, 10.0, 5.0)
	}
	
	runtime.execute_executor({
		"name": "transform3d_axes",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": props
	})
	
	assert_eq(node.position, Vector3(100, 10, -100), "X,Z Loc Axis isolation failed")
	assert_eq(node.scale, Vector3(2, 10, 2), "Y Scale Axis isolation failed")

func test_transform3d_supports_camera_and_marker():
	var camera = Camera3D.new()
	add_child_autofree(camera)
	camera.position = Vector3(0, 2, 6)
	var runtime = _make_runtime(camera)
	runtime.execute_executor({
		"name": "transform3d_camera",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": {
			"operation": "Set",
			"space": "Local",
			"enable_loc": true,
			"loc_mode": "Relative",
			"target_loc": Vector3(0, 0, -2)
		}
	})
	assert_almost_eq(camera.position.z, 4.0, 0.001, "Camera3D local translation failed")

	var marker = Marker3D.new()
	add_child_autofree(marker)
	marker.global_position = Vector3(5, 3, -5)
	runtime = _make_runtime(marker)
	runtime.execute_executor({
		"name": "transform3d_marker",
		"category": "Executor",
		"brick_type": "Transform3D",
		"properties": {
			"operation": "Set",
			"space": "Global",
			"enable_loc": true,
			"loc_mode": "Absolute",
			"target_loc": Vector3(7, 4, -3)
		}
	})
	assert_eq(marker.global_position, Vector3(7, 4, -3), "Marker3D global translation failed")
