@tool
extends GutTest

## test_dirty_scene_flag.gd
## Regression test: Dirty scene flag must stay clear until users make changes
## P0 - CRITICAL: Scenes should NOT be marked dirty without user changes

var PersistenceManager = load("res://addons/gdlink/editor/graph/persistence_manager.gd")
var persistence

func before_each():
	persistence = PersistenceManager.new()

func after_each():
	persistence = null

## TEST 1: Runtime _ready Does Not Trigger Dirty Flag
func test_runtime_ready_no_property_changes():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup brick data
	var bricks = [
		{
			"id": "listener1",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"properties": {"use_pulse_mode": true, "frequency": 0},
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(parent_node, bricks, [])

	# Capture initial metadata state
	var initial_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(parent_node).duplicate(true)

	# Add runtime child (triggers _ready)
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	parent_node.add_child(runtime)

	# Allow one frame for any deferred calls
	await get_tree().process_frame

	# CRITICAL: Metadata should NOT have changed
	var after_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(parent_node)

	# Compare metadata (should be identical)
	var initial_json = JSON.stringify(initial_metadata)
	var after_json = JSON.stringify(after_metadata)

	assert_eq(initial_json, after_json, "Runtime _ready should NOT modify parent metadata (would trigger dirty flag)")

	parent_node.free()

## TEST 2: Property Read-Only Access Does Not Dirty Scene
func test_property_read_only_access():
	var test_node = Node2D.new()
	add_child(test_node)

	# Setup metadata
	var bricks = [
		{
			"id": "listener1",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Keyboard",
			"properties": {"key": "Space", "trigger_mode": "On Press"},
			"position": Vector2(100, 100),
			"state_mask": 1
		}
	]
	persistence.save_bricks(test_node, bricks, [])

	# Capture initial state
	var initial_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node).duplicate(true)

	# Simulate read-only operations (like Inspector viewing)
	var loaded = persistence.load_bricks(test_node)
	var _unused_bricks = loaded.get("bricks", [])
	var _unused_meta = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node)

	# Allow one frame
	await get_tree().process_frame

	# CRITICAL: Metadata should be unchanged
	var after_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node)
	var initial_json = JSON.stringify(initial_metadata)
	var after_json = JSON.stringify(after_metadata)

	assert_eq(initial_json, after_json, "Read-only access should NOT modify metadata")

	test_node.free()

## TEST 3: _process Loop Does Not Modify Metadata
func test_process_loop_stability():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup brick data
	var bricks = [
		{
			"id": "listener1",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(parent_node, bricks, [])

	# Capture initial metadata
	var initial_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(parent_node).duplicate(true)

	# Add runtime (which has _process method)
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	parent_node.add_child(runtime)

	# Allow _process to run for multiple frames
	for i in range(10):
		await get_tree().process_frame

	# CRITICAL: Metadata should NOT have been modified by _process loop
	var after_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(parent_node)
	var initial_json = JSON.stringify(initial_metadata)
	var after_json = JSON.stringify(after_metadata)

	assert_eq(initial_json, after_json, "_process loop should NOT modify metadata (would cause dirty flag)")

	parent_node.free()

## TEST 4: Multiple Node Switches Do Not Accumulate Dirty Flags
func test_multiple_switches_no_dirty_accumulation():
	var node_a = Node2D.new()
	var node_b = Node2D.new()
	add_child(node_a)
	add_child(node_b)

	# Setup both nodes
	var bricks_a = [{
		"id": "listener_a",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	var bricks_b = [{
		"id": "listener_b",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]

	persistence.save_bricks(node_a, bricks_a, [])
	persistence.save_bricks(node_b, bricks_b, [])

	# Capture initial states
	var initial_a = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(node_a).duplicate(true)
	var initial_b = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(node_b).duplicate(true)

	# Perform 20 rapid switches
	for i in range(20):
		if i % 2 == 0:
			persistence.load_bricks(node_a)
		else:
			persistence.load_bricks(node_b)

	# Allow settling
	await get_tree().process_frame

	# CRITICAL: Metadata should be unchanged
	var after_a = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(node_a)
	var after_b = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(node_b)

	assert_eq(JSON.stringify(initial_a), JSON.stringify(after_a), "Node A metadata should be unchanged after 20 switches")
	assert_eq(JSON.stringify(initial_b), JSON.stringify(after_b), "Node B metadata should be unchanged after 20 switches")

	node_a.free()
	node_b.free()

## TEST 5: Tool Script Property Validation Does Not Write
func test_validate_property_no_write():
	var test_node = Node2D.new()
	add_child(test_node)

	# Setup metadata
	var bricks = [
		{
			"id": "listener1",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"properties": {"use_pulse_mode": false, "frequency": 60},
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(test_node, bricks, [])

	# Capture initial metadata
	var initial_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node).duplicate(true)

	# Simulate Inspector validation (calls _validate_property, _get_property_list, etc.)
	# This is implicit when nodes are in the editor, but we can trigger by accessing properties

	# Add runtime to trigger property validation
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	test_node.add_child(runtime)

	# Access properties (triggers validation)
	if runtime.has_method("_get_property_list"):
		var _unused_props = runtime._get_property_list()

	await get_tree().process_frame

	# CRITICAL: Metadata should NOT be modified by validation
	var after_metadata = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node)
	var initial_json = JSON.stringify(initial_metadata)
	var after_json = JSON.stringify(after_metadata)

	assert_eq(initial_json, after_json, "_validate_property and _get_property_list should NOT write to metadata")

	test_node.free()

## TEST 6: Empty Scene Load Does Not Create Dirty Flag
func test_empty_scene_load_no_dirty():
	var test_node = Node2D.new()
	add_child(test_node)

	# Node has NO logic bricks data initially
	assert_false(test_node.has_meta("logic_bricks_data"), "Node should start without metadata")

	# Load (should return empty)
	var loaded = persistence.load_bricks(test_node)
	assert_eq(loaded.get("bricks", []).size(), 0, "Should return empty bricks")

	await get_tree().process_frame

	# CRITICAL: Loading an empty node should NOT create metadata
	assert_false(test_node.has_meta("logic_bricks_data"), "Loading empty node should NOT create metadata (would dirty scene)")

	test_node.free()

## TEST 7: Scene Reload Idempotence
func test_scene_reload_idempotent():
	var test_node = Node2D.new()
	add_child(test_node)

	# Setup metadata
	var bricks = [
		{
			"id": "listener1",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(test_node, bricks, [])

	# Capture initial state
	var initial_json = JSON.stringify(load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node))

	# Simulate 5 scene reloads (load same data multiple times)
	for i in range(5):
		var loaded = persistence.load_bricks(test_node)
		# Immediately save back (idempotent operation)
		persistence.save_bricks(test_node, loaded.get("bricks", []), loaded.get("connections", []))

	# CRITICAL: Data should be unchanged after 5 reload cycles
	var final_json = JSON.stringify(load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node))
	assert_eq(initial_json, final_json, "Scene reload should be idempotent (no data drift)")

	test_node.free()

## TEST 8: Tool Script Engine.is_editor_hint() Guard
func test_editor_hint_guard_respected():
	# This test verifies that tool scripts check Engine.is_editor_hint()
	# In headless mode, is_editor_hint() should be FALSE

	assert_false(Engine.is_editor_hint(), "In headless test mode, is_editor_hint() should be FALSE")

	var test_node = Node2D.new()
	add_child(test_node)

	# Setup metadata
	var bricks = [{
		"id": "listener1",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	persistence.save_bricks(test_node, bricks, [])

	# Capture initial
	var initial_json = JSON.stringify(load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node))

	# Add runtime
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	test_node.add_child(runtime)

	# Wait for any editor-specific code to (not) run
	await get_tree().process_frame

	# Since is_editor_hint() is FALSE, no editor-specific modifications should occur
	var after_json = JSON.stringify(load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node))
	assert_eq(initial_json, after_json, "Tool script should NOT modify data when is_editor_hint() is FALSE")

	test_node.free()

