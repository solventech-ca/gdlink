extends "res://addons/gut/test.gd"
const _GraphStore = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")  # writes graphs in the 2.0 format


func before_each():
	pass

func test_listener_state_filtering_shared_gate():
	# Scenario:
	# Active State: 1
	# Listener A (Mask 1) -> Gate
	# Listener B (Mask 2) -> Gate
	# Gate (Mask 3) -> Executor (Add 1 to counter)
	
	# Use a container as the "Game Object"
	var game_obj = Node2D.new()
	game_obj.name = "GameObject"
	add_child_autofree(game_obj)
	
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "LogicRuntime"
	
	# Logic Data
	var listener_1 = { "name": "S1", "category": "Listener", "brick_type": "Always", "enabled": true, "properties": { "state_mask": 1, "pulse": true } }
	var listener_2 = { "name": "S2", "category": "Listener", "brick_type": "Always", "enabled": true, "properties": { "state_mask": 2, "pulse": true } }
	var gate = { "name": "C1", "category": "Gate", "brick_type": "AND", "enabled": true, "properties": { "state_mask": 3 } }
	var executor = { "name": "A1", "category": "Executor", "brick_type": "Variable", "enabled": true, "properties": {
		"state_mask": 3,
		"operation": "Add",
		"property_name": "counter",
		"value_type": "Number",
		"numeric_value": 1.0,
		"scope": "Local",
	} }
	
	var bricks_list = [listener_1, listener_2, gate, executor]
	var conns = [
		{"from_brick": "S1", "to_brick": "C1"},
		{"from_brick": "S2", "to_brick": "C1"},
		{"from_brick": "C1", "to_brick": "A1"}
	]
	
	# Correct Metadata Structure (logic_bricks_data)
	game_obj.set_meta("logic_bricks_data", _GraphStore.stored_from_records({
		"bricks": bricks_list,
		"connections": conns,
	}))
	
	game_obj.set_meta("local_variables", {"counter": 0.0})
	game_obj.set_meta("_logic_state_mask", 1) # Initialize shared mask logic
	
	# Init: _ready loads the graph set above
	game_obj.add_child(runtime)
	
	# Force State 1
	runtime.state_mask = 1
	# logic_brick_runtime syncs from meta at start of _execute_bricks, so meta is critical
	
	# Run Frame 1
	runtime._execute_bricks()
	
	var vars = game_obj.get_meta("local_variables")
	# Assert
	assert_eq(vars["counter"], 1.0, "Counter should be 1 (Only state 1 listener fired)")
	
	# Force State 2
	game_obj.set_meta("_logic_state_mask", 2)
	runtime.state_mask = 2
	
	# Run Frame 2
	runtime._execute_bricks()
	vars = game_obj.get_meta("local_variables")
	
	# Should be 2 now (1 from prev + 1 from state 2 listener)
	assert_eq(vars["counter"], 2.0, "Counter should be 2 (State 2 listener fired)")
	
	# Force State 4 (No listeners)
	game_obj.set_meta("_logic_state_mask", 4)
	runtime.state_mask = 4
	runtime._execute_bricks()
	vars = game_obj.get_meta("local_variables")
	assert_eq(vars["counter"], 2.0, "Counter should still be 2 (State 4 has no listeners)")
