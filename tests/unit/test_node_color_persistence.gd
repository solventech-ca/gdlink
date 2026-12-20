@tool
extends GutTest

## test_node_color_persistence.gd
## Regression test: Node colors must persist across scene switches
## P0 - CRITICAL: Logic Node Colors must persist across node switching and scene reload

var PersistenceManager = load("res://addons/gdlink/editor/graph/persistence_manager.gd")
var persistence

func before_each():
	persistence = PersistenceManager.new()

func after_each():
	persistence = null

## TEST 1: Node Color Persists After Save/Load
func test_node_color_saved_and_loaded():
	var test_node = Node2D.new()
	add_child(test_node)

	# Save custom color as metadata
	var custom_color = Color(1.0, 0.5, 0.0, 1.0)  # Orange
	test_node.set_meta("logic_brick_color", custom_color)

	# Save brick data with color metadata
	var bricks = [
		{
			"id": "listener_colored",
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"properties": {},
			"position": Vector2.ZERO,
			"state_mask": 1,
			"color": custom_color  # Brick-level color
		}
	]

	persistence.save_bricks(test_node, bricks, [])

	# Load and verify color persists
	var loaded_data = persistence.load_bricks(test_node)
	var loaded_bricks = loaded_data.get("bricks", [])

	assert_eq(loaded_bricks.size(), 1, "Should load 1 brick")
	var loaded_brick = loaded_bricks[0]
	var loaded_color = loaded_brick.get("color", Color.WHITE)

	# Verify color persisted
	assert_almost_eq(loaded_color.r, custom_color.r, 0.01, "Red channel should persist")
	assert_almost_eq(loaded_color.g, custom_color.g, 0.01, "Green channel should persist")
	assert_almost_eq(loaded_color.b, custom_color.b, 0.01, "Blue channel should persist")

	# Verify node metadata color persists
	if test_node.has_meta("logic_brick_color"):
		var node_color = test_node.get_meta("logic_brick_color")
		assert_almost_eq(node_color.r, custom_color.r, 0.01, "Node metadata color should persist")

	test_node.free()

## TEST 2: Multiple Node Colors Persist Independently
func test_multiple_nodes_color_isolation():
	var node_a = Node2D.new()
	var node_b = Node2D.new()
	add_child(node_a)
	add_child(node_b)

	# Setup Node A with RED bricks
	var red_color = Color(1.0, 0.0, 0.0, 1.0)
	var bricks_a = [
		{"id": "red_listener", "type": "Listener", "category": "Listener", "brick_type": "Always", "color": red_color, "position": Vector2.ZERO, "state_mask": 1}
	]
	persistence.save_bricks(node_a, bricks_a, [])

	# Setup Node B with BLUE bricks
	var blue_color = Color(0.0, 0.0, 1.0, 1.0)
	var bricks_b = [
		{"id": "blue_listener", "type": "Listener", "category": "Listener", "brick_type": "Always", "color": blue_color, "position": Vector2.ZERO, "state_mask": 1}
	]
	persistence.save_bricks(node_b, bricks_b, [])

	# Load Node A - should be RED
	var loaded_a = persistence.load_bricks(node_a)
	var color_a = loaded_a.get("bricks", [])[0].get("color", Color.WHITE)
	assert_almost_eq(color_a.r, 1.0, 0.01, "Node A should be RED")
	assert_almost_eq(color_a.b, 0.0, 0.01, "Node A should NOT be BLUE")

	# Load Node B - should be BLUE
	var loaded_b = persistence.load_bricks(node_b)
	var color_b = loaded_b.get("bricks", [])[0].get("color", Color.WHITE)
	assert_almost_eq(color_b.b, 1.0, 0.01, "Node B should be BLUE")
	assert_almost_eq(color_b.r, 0.0, 0.01, "Node B should NOT be RED")

	node_a.free()
	node_b.free()

## TEST 3: Scene Save/Reload Preserves Colors
func test_scene_reload_preserves_colors():
	var test_node = Node2D.new()
	add_child(test_node)

	# Create bricks with distinct colors
	var colors = [
		Color(1.0, 0.0, 0.0, 1.0),  # Red
		Color(0.0, 1.0, 0.0, 1.0),  # Green
		Color(0.0, 0.0, 1.0, 1.0)   # Blue
	]

	var bricks = []
	for i in range(3):
		bricks.append({
			"id": "brick_%d" % i,
			"type": "Listener",
			"category": "Listener",
			"brick_type": "Always",
			"color": colors[i],
			"position": Vector2(i * 100, 0),
			"state_mask": 1
		})

	# Save bricks
	persistence.save_bricks(test_node, bricks, [])

	# Simulate scene unload/reload by clearing and reloading
	var loaded_data = persistence.load_bricks(test_node)
	var loaded_bricks = loaded_data.get("bricks", [])

	# Verify all colors persisted correctly
	assert_eq(loaded_bricks.size(), 3, "Should load 3 bricks")

	for i in range(3):
		var loaded_color = loaded_bricks[i].get("color", Color.WHITE)
		var expected_color = colors[i]
		assert_almost_eq(loaded_color.r, expected_color.r, 0.01, "Brick %d red channel should persist" % i)
		assert_almost_eq(loaded_color.g, expected_color.g, 0.01, "Brick %d green channel should persist" % i)
		assert_almost_eq(loaded_color.b, expected_color.b, 0.01, "Brick %d blue channel should persist" % i)

	test_node.free()

## TEST 4: Default Color Handling (No Color Set)
func test_default_color_behavior():
	var test_node = Node2D.new()
	add_child(test_node)

	# Save brick WITHOUT color property
	var bricks = [
		{"id": "no_color_brick", "type": "Listener", "category": "Listener", "brick_type": "Always", "position": Vector2.ZERO, "state_mask": 1}
	]
	persistence.save_bricks(test_node, bricks, [])

	# Load and check default color behavior
	var loaded_data = persistence.load_bricks(test_node)
	var loaded_bricks = loaded_data.get("bricks", [])
	var brick = loaded_bricks[0]

	# No colour was set, so none is invented on load: the editor then draws the brick in its category colour.
	assert_false(brick.has("color") and brick.get("color") != null, "A brick saved without a colour loads without one (got %s)" % str(brick.get("color")))

	test_node.free()

## TEST 5: Color Survives Multiple Save Cycles
func test_color_stability_multiple_saves():
	var test_node = Node2D.new()
	add_child(test_node)

	var original_color = Color(0.8, 0.2, 0.6, 1.0)  # Purple
	var bricks = [
		{"id": "purple_brick", "type": "Listener", "category": "Listener", "brick_type": "Always", "color": original_color, "position": Vector2.ZERO, "state_mask": 1}
	]

	# Perform 10 save/load cycles
	for i in range(10):
		persistence.save_bricks(test_node, bricks, [])
		var loaded = persistence.load_bricks(test_node)
		bricks = loaded.get("bricks", [])

	# After 10 cycles, color should still be original
	var final_color = bricks[0].get("color", Color.WHITE)
	assert_almost_eq(final_color.r, original_color.r, 0.01, "Color red should survive 10 cycles")
	assert_almost_eq(final_color.g, original_color.g, 0.01, "Color green should survive 10 cycles")
	assert_almost_eq(final_color.b, original_color.b, 0.01, "Color blue should survive 10 cycles")

	test_node.free()

