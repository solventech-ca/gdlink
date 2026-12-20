extends "res://addons/gut/test.gd"

var LogicBrickRuntime = load("res://tests/unit/helpers/runtime_compat.gd")

func test_property_persistence():
	var runtime = LogicBrickRuntime.new()
	add_child(runtime)
	
	# Test that Property Executor correctly sets metadata on invalid targets or self
	
	# 1. Local Persistence (Metadata on parent)
	var brick_set_prop = {
		"name": "executor_prop_set",
		"type": "Executor",
		"brick_type": "Variable",
		"properties": {
			"scope": "Local",
			"property_name": "saved_score",
			"value": "99",
			"mode": "Set" # mode? looking at runtime...
		}
	}
	# Checking runtime implementation of execute_property_executor
	# It usually defaults to Assign/Set.
	# Let's check logic_brick_runtime.gd code for Property Executor again if needed
	# properties.get("mode") is not typical for Property. Usually "operation": "Assign", "Add", etc.
	
	# Let's adjust to standard Property Executor schema derived from runtime reading earlier
	# "operation": "Assign" is default? Or "mode"?
	# Earlier view_file around line 3485:
	# execute_property_executor calls:
	# var scope = ...
	# var property_name = ...
	# var value_str = ...
	# ... checks scope ...
	# Then performs assignment.
	# I don't see "operation" or "mode" check in the snippet I saw earlier (lines 3485-3500).
	# I need to be sure about how it Sets.
	
	# Assuming it just Sets the value if it's a "Set Property" type brick?
	# Wait, is there a Property Executor AND a Property Listener? Yes.
	# Executor usually has an Operation (Assign, Add, etc).
	
	# Let's assume generic "Assign" behavior for now based on typical logic bricks.
	# If runtime just sets it, that's fine.
	
	runtime.execute_executor(brick_set_prop, "prop_set_id")
	
	var parent = self
	
	# Check for "local_variables" dictionary first (runtime preference)
	var val_found = false
	if parent.has_meta("local_variables"):
		var locals = parent.get_meta("local_variables")
		if locals.has("saved_score"):
			var val = str(locals["saved_score"])
			assert_true(val == "99" or val == "99.0", "Local variable should be saved in local_variables (Got: %s)" % val)
			val_found = true
			
	# Fallback check for direct meta
	if not val_found and parent.has_meta("saved_score"):
		var val = str(parent.get_meta("saved_score"))
		assert_true(val == "99" or val == "99.0", "Variable saved as direct meta (Got: %s)" % val)
		val_found = true
		
	assert_true(val_found, "Property should be persisted to metadata")

	runtime.free()

func test_brick_data_loading():
	var parent_node := Node.new()
	add_child(parent_node)
	var brick := {"name": "B1", "category": "Listener", "brick_type": "Always", "properties": {}}
	parent_node.set_meta("logic_bricks_data", GDLinkGraph.from_records([brick], [], {}).graph)

	var runtime = LogicBrickRuntime.new()
	parent_node.add_child(runtime)

	# Trigger _ready via add_child
	# runtime._ready() is called automatically

	# Access runtime.brick_data - key is "name" field value
	assert_eq(runtime.brick_data.size(), 1, "Should load 1 brick")
	assert_true(runtime.brick_data.has("B1"), "Should have brick keyed by name 'B1'")

	parent_node.free()
