@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## test_save_load_cycle.gd
## Comprehensive tests for save/load roundtrip, scene switching, and race conditions
## Addresses critical regressions: phantom save, rename duplication, save failure

var BrickFactory = load("res://addons/gdlink/editor/bricks/brick_factory.gd")
var ConnectionManager = load("res://addons/gdlink/editor/graph/connection_manager.gd")
var PersistenceManager = load("res://addons/gdlink/editor/graph/persistence_manager.gd")

var factory
var persistence

func before_each():
	factory = BrickFactory.new()
	persistence = PersistenceManager.new()

func after_each():
	factory = null
	persistence = null

## TEST 1: Save/Load Roundtrip - Verify idempotent serialization
func test_save_load_roundtrip_idempotent():
	var test_node = Node.new()
	add_child(test_node)
	
	# Create complex brick data
	var original_bricks = [
		{
			"id": "listener_w",
			"type": "Keyboard",
			"category": "Listener",
			"brick_type": "Keyboard",
			"properties": {
				"key": "W",
				"trigger_mode": "While Held",
				"pulse": false,
				"invert": false,
				"require_shift": false
			},
			"position": Vector2(100, 100),
			"state_mask": 1,
			"enabled": true
		},
		{
			"id": "gate_and",
			"type": "AND",
			"category": "Gate",
			"brick_type": "AND",
			"properties": {
				"gate_type": "AND"
			},
			"position": Vector2(250, 100),
			"state_mask": 1,
			"enabled": true
		},
		{
			"id": "executor_motion",
			"type": "Motion2D",
			"category": "Executor",
			"brick_type": "Motion2D",
			"properties": {
				"physics_mode": "Simple",
				"motion_type": "move",
				"vector": Vector3(1, 0, 0),
				"speed": 200.0,
				"normalize_diagonal_speed": true
			},
			"position": Vector2(400, 100),
			"state_mask": 1,
			"enabled": true
		}
	]
	
	var original_connections = [
		{"from_brick": "listener_w", "from_port": 0, "to_brick": "gate_and", "to_port": 0},
		{"from_brick": "gate_and", "from_port": 0, "to_brick": "executor_motion", "to_port": 0}
	]
	
	# SAVE CYCLE 1
	persistence.save_bricks(test_node, original_bricks, original_connections)
	
	# Verify metadata exists
	assert_true(test_node.has_meta("logic_bricks_data"), "Metadata should exist after save")
	
	# LOAD
	var loaded_data = persistence.load_bricks(test_node)
	var loaded_bricks = loaded_data.get("bricks", [])
	var loaded_connections = loaded_data.get("connections", [])
	
	# Verify counts
	assert_eq(loaded_bricks.size(), 3, "Should load 3 bricks")
	assert_eq(loaded_connections.size(), 2, "Should load 2 LGE connections")
	
	# Verify brick properties
	var listener = loaded_bricks[0]
	assert_eq(str(listener.get("name")), "listener_w", "Listener ID should persist")
	assert_eq(listener.get("brick_type"), "Keyboard", "Listener type should persist")
	assert_eq(listener.get("properties", {}).get("key"), "W", "Property should persist")
	
	# SAVE CYCLE 2 (verify idempotent - no changes should occur)
	persistence.save_bricks(test_node, loaded_bricks, loaded_connections)
	var second_load = persistence.load_bricks(test_node)
	
	# Verify data identical after second save
	assert_eq(second_load.get("bricks", []).size(), loaded_bricks.size(), "Brick count should remain stable")
	assert_eq(second_load.get("connections", []).size(), loaded_connections.size(), "Connection count should remain stable")
	
	test_node.free()

func test_listener_to_executor_shortcut_requests_auto_gate():
	var connection_manager = ConnectionManager.new()
	var graph = GraphEdit.new()
	add_child(graph)

	var listener = BrickNode.new()
	listener.name = "listener_w"
	listener.category = "Listener"
	graph.add_child(listener)

	var executor = BrickNode.new()
	executor.name = "executor_motion"
	executor.category = "Executor"
	graph.add_child(executor)

	watch_signals(connection_manager)
	var accepted: bool = connection_manager.validate_connection("listener_w", 0, "executor_motion", 0, graph)

	assert_false(accepted, "Raw Listener -> Executor must not be accepted as a serialized edge")
	assert_signal_emitted(connection_manager, "auto_gate_needed", "Manual Listener -> Executor should request auto AND gate insertion")
	assert_signal_emitted_with_parameters(connection_manager, "auto_gate_needed", ["listener_w", "executor_motion"])

	graph.free()

## TEST 2: Empty Graph Protection - Verify race condition guard (now in PersistenceManager)
func test_race_condition_empty_graph_protection():
	var test_node = Node.new()
	add_child(test_node)
	
	# Setup: Node has bricks in metadata
	var existing_bricks = [
		{
			"id": "listener_1",
			"type": "Always",
			"category": "Listener",
			"brick_type": "Always",
			"properties": {},
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(test_node, existing_bricks, [])
	
	# Verify saved
	assert_true(test_node.has_meta("logic_bricks_data"), "Metadata should exist")
	var saved = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node)
	assert_eq(saved.get("bricks", []).size(), 1, "Should have 1 brick saved")
	
	# STEP 1: Test validate_before_save() directly — should detect the race
	var validation = persistence.validate_before_save(test_node, [], [])
	assert_false(validation.ok, "validate_before_save should detect race condition")
	assert_true(str(validation.reason).contains("Race condition"), "Reason should mention race condition")
	
	# STEP 2: verify save_bricks with empty actually blocks
	persistence.save_bricks(test_node, [], [])
	
	var after_empty_save = load("res://addons/gdlink/editor/graph/persistence_manager.gd").read_graph(test_node)
	assert_eq(after_empty_save.get("bricks", []).size(), 1, "PersistenceManager should BLOCK empty save over existing data (race guard)")
	
	# Intentional clear via clear_bricks() still works (not a race)
	persistence.clear_bricks(test_node)
	assert_false(test_node.has_meta("logic_bricks_data"), "Intentional clear should still remove metadata")
	
	test_node.free()

## TEST 3: Runtime Node Persistence - Verify LogicBrickRuntime metadata survives
func test_runtime_node_loads_metadata():
	var parent_node = Node2D.new()
	add_child(parent_node)
	
	# Save brick data to parent
	var bricks = [
		{
			"id": "listener_always",
			"name": "listener_always",
			"type": "Always",
			"category": "Listener",
			"brick_type": "Always",
			"properties": {"use_pulse_mode": true, "frequency": 0},
			"position": Vector2.ZERO,
			"state_mask": 1
		}
	]
	persistence.save_bricks(parent_node, bricks, [])
	
	# Add LogicBrickRuntime as child
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	parent_node.add_child(runtime)
	
	# Trigger _ready (happens automatically with add_child in test context)
	# Runtime should load brick data from parent
	
	# Wait for runtime to initialize (may need to call _ready manually in test)
	# (_ready ran in add_child with the graph already saved on the parent)
	
	# Verify runtime loaded the brick
	# Access runtime.brick_data (may be private, check if exposed)
	assert_eq(runtime.brick_data.size(), 1, "Runtime should load bricks from parent metadata")
	
	parent_node.free()

## TEST 5: Connection Persistence - Verify connections survive save/load
func test_connection_persistence():
	var test_node = Node.new()
	add_child(test_node)
	
	var bricks = [
		{"id": "listener_1", "type": "Always", "category": "Listener", "brick_type": "Always"},
		{"id": "gate_1", "type": "AND", "category": "Gate", "brick_type": "AND"},
		{"id": "executor_1", "type": "PRINT", "category": "Executor", "brick_type": "PRINT"}
	]
	
	var connections = [
		{"from_brick": "listener_1", "from_port": 0, "to_brick": "gate_1", "to_port": 0},
		{"from_brick": "gate_1", "from_port": 0, "to_brick": "executor_1", "to_port": 0}
	]
	
	persistence.save_bricks(test_node, bricks, connections)
	var loaded = persistence.load_bricks(test_node)
	
	var loaded_connections = loaded.get("connections", [])
	assert_eq(loaded_connections.size(), 2, "Should load 2 connections")
	
	# Verify connection structure
	var conn1 = loaded_connections[0]
	assert_eq(conn1.get("from_brick"), "listener_1", "Connection from_brick should persist")
	assert_eq(conn1.get("to_brick"), "gate_1", "Connection to_brick should persist")
	
	test_node.free()

## TEST 6: Property Edge Cases - Verify complex property types
func test_complex_property_persistence():
	var test_node = Node.new()
	add_child(test_node)
	
	var bricks = [
		{
			"id": "motion3d",
			"category": "Executor",  # GDLink 2.0 stores real bricks only
			"brick_type": "Motion3D",
			"properties": {
				"vector": Vector3(1.5, -2.3, 0.7),  # Vector3
				"physics_mode": "Character",        # String/Enum
				"speed": 123.456,                    # Float
				"clamp_input": true,                 # Boolean
				"normalize_diagonal_speed": false
			}
		}
	]
	
	persistence.save_bricks(test_node, bricks, [])
	var loaded = persistence.load_bricks(test_node)
	
	var motion_brick = loaded.get("bricks", [])[0]
	var props = motion_brick.get("properties", {})
	
	# Verify Vector3 preserved
	var vec = props.get("vector")
	if vec is Vector3:
		assert_almost_eq(vec.x, 1.5, 0.001, "Vector3.x should persist")
		assert_almost_eq(vec.y, -2.3, 0.001, "Vector3.y should persist")
	else:
		fail_test("Vector3 not properly serialized")
	
	# Verify types
	assert_eq(props.get("physics_mode"), "Character", "String property should persist")
	assert_almost_eq(props.get("speed"), 123.456, 0.001, "Float should persist")
	assert_eq(props.get("clamp_input"), true, "Boolean should persist")
	
	test_node.free()

## TEST 7: Clear Bricks - Verify metadata removal
func test_clear_bricks():
	var test_node = Node.new()
	add_child(test_node)
	
	# Save some data
	persistence.save_bricks(test_node, [{"id": "test", "category": "Listener", "brick_type": "Delay"}], [])
	assert_true(test_node.has_meta("logic_bricks_data"), "Metadata should exist")
	
	# Clear
	persistence.clear_bricks(test_node)
	assert_false(test_node.has_meta("logic_bricks_data"), "Metadata should be removed")
	
	test_node.free()

## TEST 8: Multiple Save Operations - Verify no data corruption
func test_multiple_rapid_saves():
	var test_node = Node.new()
	add_child(test_node)
	
	# Perform 10 rapid saves with incrementing data
	for i in range(10):
		var bricks = []
		for j in range(i + 1):
			bricks.append({"id": "brick_%d" % j, "type": "Always", "category": "Listener", "brick_type": "Always"})
		persistence.save_bricks(test_node, bricks, [])
	
	# Final state should have 10 bricks
	var final = persistence.load_bricks(test_node)
	assert_eq(final.get("bricks", []).size(), 10, "Final save should have 10 bricks")
	
	test_node.free()
