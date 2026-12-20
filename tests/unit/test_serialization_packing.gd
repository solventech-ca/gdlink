@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

var BrickFactory = load("res://addons/gdlink/editor/bricks/brick_factory.gd")
var factory

func before_each():
	factory = BrickFactory.new()

func after_each():
	factory = null

func test_packed_property_serialization():
	# 1. Setup Mock Brick Structure
	var brick = BrickNode.new()
	brick.name = "TestBrick"
	brick.brick_name = "Test Brick"
	brick.enabled = true
	
	var content = VBoxContainer.new()
	content.name = "ContentContainer"
	brick.add_child(content)
	
	# 2. Add Standard Property (Direct Child)
	var std_prop_container = HBoxContainer.new()
	std_prop_container.set_meta("property_name", "standard_prop")
	var std_control = LineEdit.new()
	std_control.text = "Standard Value"
	std_prop_container.add_child(std_control)
	content.add_child(std_prop_container)
	
	# 3. Add PACKED Property (Nested in Generic Row)
	var pack_row = HBoxContainer.new()
	pack_row.name = "PackRow_group1"
	# NOTE: pack_row does NOT have "property_name" meta. This triggers the bug.
	
	var packed_prop_container = HBoxContainer.new()
	packed_prop_container.set_meta("property_name", "packed_prop")
	var packed_control = SpinBox.new()
	packed_control.value = 42.0
	packed_prop_container.add_child(packed_control)
	
	pack_row.add_child(packed_prop_container)
	content.add_child(pack_row)
	
	# 4. Serialize
	var data = factory.serialize_brick(brick)
	var props = data.get("properties", {})
	
	# 5. Assertions
	assert_eq(props.get("standard_prop"), "Standard Value", "Standard property should be serialized")
	assert_eq(props.get("packed_prop"), 42.0, "Packed property should be serialized (recursively found)")
	
	brick.free()

func test_packed_property_connection():
	# 1. Setup Mock Brick Structure
	var brick = BrickNode.new()
	var content = VBoxContainer.new()
	content.name = "ContentContainer"
	brick.add_child(content)
	
	# Packed Row
	var pack_row = HBoxContainer.new()
	var packed_prop_container = HBoxContainer.new()
	packed_prop_container.set_meta("property_name", "packed_prop")
	var packed_control = SpinBox.new()
	packed_prop_container.add_child(packed_control)
	pack_row.add_child(packed_prop_container)
	content.add_child(pack_row)
	
	# 2. Connect
	factory._connect_property_controls(brick, content)
	
	# 3. Assert Connection
	# We expect the 'value_changed' signal to be connected to the factory's _on_property_changed
	# HOWEVER: _connect_property_controls connects to 'self._on_property_changed' bound to the brick.
	# Since 'factory' is the instance, we check if the signal is connected to a callable on that instance.
	
	# We can't easily check the target of the connection in GUT without complex reflection,
	# but we can check if it has ANY connections.
	var connections = packed_control.get_signal_connection_list("value_changed")
	assert_gt(connections.size(), 0, "Packed control should have signal connected")
	
	brick.free()
