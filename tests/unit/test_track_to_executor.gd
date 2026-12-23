extends GutTest

# N11 (Track To axis) and N12 (Track To target lookup) regressions found while building a 3D creature game.
# Spec: docs/specifications/executors/track_to_executor.md "Track Axis Options" and "Target Lookup".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")
const BrickFactory = preload("res://addons/gdlink/editor/bricks/brick_factory.gd")

const AXIS_VECTORS_3D := {
	"-Z": Vector3(0, 0, -1),
	"+Z": Vector3(0, 0, 1),
	"+X": Vector3(1, 0, 0),
	"-X": Vector3(-1, 0, 0),
	"+Y": Vector3(0, 1, 0),
	"-Y": Vector3(0, -1, 0),
}

const AXIS_VECTORS_2D := {
	"+X": Vector2(1, 0),
	"-X": Vector2(-1, 0),
	"+Y": Vector2(0, 1),
	"-Y": Vector2(0, -1),
}

func _make_runtime(parent: Node) -> GDLinkRuntimeCompat:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	parent.add_child(runtime)
	return runtime

func _track(runtime: GDLinkRuntimeCompat, props: Dictionary, brick_name: String = "track_to_test") -> void:
	runtime.execute_executor({
		"name": brick_name,
		"category": "Executor",
		"brick_type": "Track To",
		"properties": props
	})

# Axis tests use Position mode so they do not depend on the N12 target lookup.
func _facing_dot_3d(axis_value: String) -> float:
	var target_position := Vector3(4, 0, 3)
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_track(runtime, {"target_mode": "Position", "target_position": target_position, "track_axis": axis_value, "tracking_speed": 0.0})
	var expected_axis: Vector3 = AXIS_VECTORS_3D[_canonical(axis_value)]
	var facing: Vector3 = (host.global_transform.basis * expected_axis).normalized()
	return facing.dot((target_position - host.global_position).normalized())

func _canonical(axis_value: String) -> String:
	match axis_value:
		"X": return "+X"
		"Y": return "+Y"
		"Z": return "+Z"
		"Y (Up)", "": return "-Z"
	return axis_value

func test_each_3d_axis_points_at_target():
	for axis_value in AXIS_VECTORS_3D.keys():
		assert_almost_eq(_facing_dot_3d(axis_value), 1.0, 0.001, "3D track_axis %s must point at the target" % axis_value)

func test_legacy_unsigned_axes_are_positive():
	for axis_value in ["X", "Y", "Z"]:
		assert_almost_eq(_facing_dot_3d(axis_value), 1.0, 0.001, "legacy track_axis %s must act as +%s" % [axis_value, axis_value])

func test_legacy_y_up_default_keeps_minus_z_behaviour():
	# "Y (Up)" was the old editor default but never a native axis; every saved brick ran as -Z.
	assert_almost_eq(_facing_dot_3d("Y (Up)"), 1.0, 0.001, "legacy default 'Y (Up)' must keep its shipped -Z behaviour")

func test_each_2d_axis_points_at_target():
	var target_position := Vector2(30, 40)
	for axis_value in AXIS_VECTORS_2D.keys():
		var host := Node2D.new()
		add_child_autofree(host)
		var runtime := _make_runtime(host)
		_track(runtime, {"target_mode": "Position", "target_position": Vector3(target_position.x, target_position.y, 0), "track_axis": axis_value, "tracking_speed": 0.0})
		var facing: Vector2 = AXIS_VECTORS_2D[axis_value].rotated(host.global_rotation)
		assert_almost_eq(facing.dot(target_position.normalized()), 1.0, 0.001, "2D track_axis %s must point at the target" % axis_value)

func test_editor_options_match_native_axes():
	var factory = BrickFactory.new()
	var config: Dictionary = factory._get_brick_config("Executor", "Track To")["properties"]["track_axis"]
	assert_true(config["options"].has(config["default"]), "Track To default axis must be one of its options")
	for axis_value in AXIS_VECTORS_3D.keys():
		assert_true(config["options"].has(axis_value), "Track To options must offer native axis %s" % axis_value)
	var edit_object: Dictionary = factory._get_brick_config("Executor", "Edit Object")["properties"]["track_axis"]
	assert_eq(edit_object["options"], config["options"], "Edit Object Track To must offer the same axis strings")

func test_editor_selects_legacy_axis_as_canonical_option():
	var factory = BrickFactory.new()
	var parent = Control.new()
	var host = Node3D.new()
	add_child_autofree(parent)
	add_child_autofree(host)
	factory.selected_object = host
	for legacy in ["Z", "Y (Up)"]:
		var brick = factory.create_brick({
			"name": "track_axis_legacy_%s" % legacy.replace(" ", "_"),
			"type": "Executor",
			"category": "Executor",
			"brick_type": "Track To",
			"enabled": true,
			"properties": {"target_mode": "Object", "target_object": "Player", "track_axis": legacy}
		}, parent)
		var content := brick.get_node_or_null("ContentContainer") as VBoxContainer
		factory._ensure_brick_controls_ready(brick, content)
		var row := _find_control_by_property_name(content, "track_axis")
		var control: OptionButton = null
		if row:
			control = row as OptionButton if row is OptionButton else row.find_children("*", "OptionButton", true, false).front()
		assert_not_null(control, "track_axis control must exist")
		if control:
			assert_eq(control.get_item_text(control.selected), _canonical(legacy), "saved axis '%s' must open as its canonical option" % legacy)

func test_target_outside_current_scene_is_found_via_root():
	var target := Node3D.new()
	target.name = "N12RootTarget"
	get_tree().root.add_child(target)
	target.global_position = Vector3(5, 0, 0)
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_track(runtime, {"target_mode": "Object", "target_object": "N12RootTarget", "track_axis": "-Z", "tracking_speed": 0.0})
	var facing: Vector3 = (host.global_transform.basis * Vector3(0, 0, -1)).normalized()
	assert_almost_eq(facing.dot(Vector3(1, 0, 0)), 1.0, 0.001, "Track To must find a target added under the tree root")
	target.free()

func test_missing_target_warns_once():
	var host := Node3D.new()
	add_child_autofree(host)
	var runtime := _make_runtime(host)
	_track(runtime, {"target_mode": "Object", "target_object": "N12NoSuchNode", "track_axis": "-Z", "tracking_speed": 0.0}, "track_missing")
	runtime._adapter.run_ticks(3) # same brick instance keeps firing every tick
	var warnings := 0
	for err in get_errors():
		if str(err.code).contains("N12NoSuchNode") or str(err.rationale).contains("N12NoSuchNode"):
			warnings += 1
			err.handled = true
	assert_eq(warnings, 1, "a missing Track To target must warn exactly once per brick")
	assert_eq(host.global_transform.basis, Basis(), "a missing target must not rotate the host")

func _find_control_by_property_name(node: Node, property_name: String) -> Control:
	if node is Control and str(node.get_meta("property_name", "")) == property_name:
		return node
	for child in node.get_children():
		var control := _find_control_by_property_name(child, property_name)
		if control:
			return control
	return null

# Lock-on (find the closest target and aim the player at it): Edit Object Track To with
# Turn About Up turns a creature only about its own up - on a wall it keeps standing on the wall - at most Turn Rate.
func _edit_track(runtime: GDLinkRuntimeCompat, props: Dictionary) -> void:
	runtime.execute_executor({"name": "edit_track_test", "category": "Executor", "brick_type": "Edit Object",
		"properties": {"operation": "Track To", "target_mode": "Position", "track_axis": "+Z", "track_turn": "Turn About Up"}.merged(props, true)})

func test_track_turn_about_up_keeps_the_creature_on_its_surface():
	# On the floor, target ahead-right and 2 m up: it turns flat (up stays world up), +Z toward the target's spot.
	var floor_host := CharacterBody3D.new()
	add_child_autofree(floor_host)
	_edit_track(_make_runtime(floor_host), {"target_position": Vector3(4, 2, 3)})
	var f := floor_host.global_basis.z
	gut.p("floor: up %s, +Z %s" % [str(floor_host.global_basis.y), str(f)])
	assert_almost_eq(floor_host.global_basis.y.dot(Vector3.UP), 1.0, 0.001, "floor: still upright")
	assert_almost_eq(Vector2(f.x, f.z).normalized().dot(Vector2(4, 3).normalized()), 1.0, 0.001, "floor: faces the target's spot")
	# On a wall (up = +X): the turn stays in the wall's plane.
	var wall_host := CharacterBody3D.new()
	add_child_autofree(wall_host)
	wall_host.global_basis = Basis(Vector3(0, 0, 1), -PI / 2.0)   # its up (+Y) now points along +X
	wall_host.up_direction = Vector3(1, 0, 0)
	_edit_track(_make_runtime(wall_host), {"target_position": Vector3(0.5, 3, 0)})
	gut.p("wall: up %s, +Z %s" % [str(wall_host.global_basis.y), str(wall_host.global_basis.z)])
	assert_almost_eq(wall_host.global_basis.y.dot(Vector3(1, 0, 0)), 1.0, 0.001, "wall: still standing on the wall")
	assert_almost_eq(wall_host.global_basis.z.dot(Vector3(0, 1, 0)), 1.0, 0.001, "wall: faces up the wall toward the target")
	# Turn Rate: 120 deg/s over one logic tick (2.0.1: the tick, not the physics step) -> 2 deg per call at 60 Hz.
	var slow := CharacterBody3D.new()
	add_child_autofree(slow)
	var slow_rt = _make_runtime(slow)
	_edit_track(slow_rt, {"target_position": Vector3(5, 0, 0), "turn_rate": 120.0})
	var turned := rad_to_deg(Vector3(0, 0, 1).angle_to(slow.global_basis.z))
	gut.p("turn rate 120 deg/s: turned %.2f deg in one call" % turned)
	assert_almost_eq(turned, 120.0 * slow_rt._adapter.runtime._tick_delta, 0.05, "Turn Rate limits each call")


func test_2d_target_bound_to_vector2_variable_aims_without_warning():
	# 2D games keep aim points in Vector2 variables (turrets in a 2D game); the Vector3 field takes them with z = 0.
	var target_position := Vector2(-30, 40)
	var host := Node2D.new()
	add_child_autofree(host)
	host.set_meta("local_variables", {"aim_point": target_position})
	var runtime := _make_runtime(host)
	_track(runtime, {"target_mode": "Position", "target_position": Vector3.ZERO, "track_axis": "+X", "tracking_speed": 0.0,
		"target_position_var_mode": true, "target_position_var_scope": false, "target_position_var_name": "aim_point"})
	var facing: Vector2 = Vector2.RIGHT.rotated(host.global_rotation)
	assert_almost_eq(facing.dot(target_position.normalized()), 1.0, 0.001, "a Vector2 variable must aim a 2D Track To")
