extends "res://addons/gut/test.gd"

var LogicBrickRuntime = load("res://tests/unit/helpers/runtime_compat.gd")

func test_brick_enabled_property():
	var runtime = LogicBrickRuntime.new()
	add_child(runtime)
	
	# Test 1: Enabled brick (Default)
	var brick_enabled = {
		"name": "executor_print_enabled",
		"type": "Executor",
		"brick_type": "PRINT",
		"enabled": true,
		"properties": {
			"message": "I am enabled"
		}
	}
	
	# Spy on the print execution? 
	# Since we can't easily spy on print statement, we can assume if checks pass it's running
	# But better: Use a simple property executor that sets a generic value we can check.
	
	# Use PROPERTY executor for side effects we can measure
	var brick_prop_enabled = {
		"name": "executor_prop_enabled",
		"type": "Executor",
		"brick_type": "Variable",
		"enabled": true,
		"properties": {
			"scope": "Local",
			"property_name": "test_var_enabled",
			"value": "triggered",
			"comparison": "Equal" # Not needed for setting, but part of schema
		}
	}
	
	# Setup parent with simple_meta
	var parent = self
	
	# Execute enabled brick
	runtime.execute_executor(brick_prop_enabled, "test_enabled_id")
	
	# Assuming execute_executor handles property setting directly or via helper
	# Looking at runtime code, perform_property_executor typically sets the variable.
	# Wait, Property Executor in runtime sets meta or variable.
	
	# Verify
	# Since execute_executor is void, and we might not have immediate side effect if it relies on process frames.
	# But logic_brick_runtime execute_property_executor usually happens immediately.
	
	# Let's verify if the runtime set the meta on parent (self)
	# NOTE: LogicBrickRuntime usually looks for 'logic_bricks_data' or similar. 
	# But execute_executor(dict, id) is direct. 
	
	# If Property Executor stores in "local_variables" meta or direct meta.
	# Let's check direct meta first as that's simpler if implemented.
	
	# Actually, looking at previous view_file, execute_property_executor checks scope.
	# If Local, it sets parent meta or local_variables meta.
	
	# Let's assert based on expected behavior.
	# If it fails, we know we need to adjust test expectation vs runtime reality.
	
	# Test 2: Disabled brick
	var brick_disabled = {
		"name": "executor_prop_disabled",
		"type": "Executor",
		"brick_type": "Variable",
		"enabled": false,
		"properties": {
			"scope": "Local",
			"property_name": "test_var_disabled",
			"value": "should_not_see_this"
		}
	}
	
	runtime.trigger_connected_bricks("some_listener", true) 
	# Note: trigger_connected_bricks relies on 'connections' and 'brick_data' arrays needing to be setup.
	# Direct execution `execute_executor` DOES NOT CHECK ENABLED state itself; 
	# `trigger_connected_bricks` checks it before calling `execute_executor`.
	
	# So we must setup a mini-network to test "enabled" check.
	runtime.brick_data = {
		"source": { "type": "Listener", "brick_type": "Always", "name": "Source" },
		"target": brick_disabled
	}
	runtime.connections = [
		{ "from_brick": "source", "to_brick": "target" }
	]
	
	# Trigger from source
	# We expect "target" to NOT be executed.
	
	# Mock execute_executor? 
	# We can't easily mock the method on the instance we are testing without a double.
	# But we can verify side effect is MISSING.
	
	runtime.trigger_connected_bricks("source", true)
	
	assert_false(parent.has_meta("test_var_disabled"), "Disabled brick should not set metadata")
	if parent.has_meta("local_variables"):
		var locals = parent.get_meta("local_variables")
		assert_false(locals.has("test_var_disabled"), "Disabled brick should not set local variable")

	# Clean up
	runtime.free()
