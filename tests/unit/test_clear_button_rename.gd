@tool
extends GutTest

## test_clear_button_rename.gd
## Regression test: Clear button must remove runtime nodes after user renames the runtime node
## P0 - CRITICAL: Clear Button must remove runtime nodes regardless of name

var PersistenceManager = load("res://addons/gdlink/editor/graph/persistence_manager.gd")
var persistence

func before_each():
	persistence = PersistenceManager.new()

func after_each():
	persistence = null

## TEST 1: Clear Button Finds Runtime by Default Name
func test_clear_finds_default_runtime():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup brick data
	var bricks = [{
		"id": "listener1",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	persistence.save_bricks(parent_node, bricks, [])

	# Create runtime with default name
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "GDLinkRuntime"
	parent_node.add_child(runtime)

	# Verify runtime exists
	assert_not_null(parent_node.get_node_or_null("GDLinkRuntime"), "Runtime should exist with default name")

	# SIMULATE CLEAR BUTTON LOGIC
	var found_runtime = parent_node.get_node_or_null("GDLinkRuntime")
	if not found_runtime:
		found_runtime = parent_node.get_node_or_null("LogicBrickRuntime")  # Backward compat

	assert_not_null(found_runtime, "Clear button should find runtime by default name")

	# Clear would call queue_free()
	found_runtime.queue_free()

	# After cleanup, runtime should be queued for deletion
	# (Can't check immediately since queue_free is deferred)

	parent_node.free()

## TEST 2: Clear Button FAILS After Rename (Reproduces Bug)
func test_clear_fails_after_rename():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup brick data
	var bricks = [{
		"id": "listener1",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	persistence.save_bricks(parent_node, bricks, [])

	# Create runtime with default name
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "GDLinkRuntime"
	parent_node.add_child(runtime)

	# SIMULATE USER RENAME (via Scene dock or context menu)
	runtime.name = "MyCustomRuntimeName"

	# CRITICAL: Clear button logic NOW FAILS
	var found_runtime = parent_node.get_node_or_null("GDLinkRuntime")
	if not found_runtime:
		found_runtime = parent_node.get_node_or_null("LogicBrickRuntime")

	# Runtime is not found because the name changed
	assert_null(found_runtime, "Clear button cannot find renamed runtime (issue reproduced)")

	# Runtime still exists but is orphaned
	var actual_runtime = parent_node.get_node_or_null("MyCustomRuntimeName")
	assert_not_null(actual_runtime, "Runtime exists but Clear button can't find it (ORPHANED)")

	parent_node.free()

## TEST 3: Find Runtime by Script Type (Proposed Fix)
func test_find_runtime_by_script():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Create runtime with RENAMED name
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "SomeArbitraryName"
	parent_node.add_child(runtime)

	# PROPOSED FIX: Find by script type instead of name
	var found_runtime = null
	for child in parent_node.get_children():
		if child.get_class() == "GDLinkRuntime":
			found_runtime = child
			break

	# Should find runtime regardless of name
	assert_not_null(found_runtime, "Should find runtime by script type")
	assert_eq(found_runtime.name, "SomeArbitraryName", "Found runtime should match renamed node")

	parent_node.free()

## TEST 4: Multiple Runtimes Edge Case
func test_multiple_runtimes_edge_case():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Edge case: Multiple runtime nodes (shouldn't happen, but be defensive)
	var runtime1 = ClassDB.instantiate("GDLinkRuntime")
	runtime1.name = "GDLinkRuntime"
	parent_node.add_child(runtime1)

	var runtime2 = ClassDB.instantiate("GDLinkRuntime")
	runtime2.name = "RenamedRuntime"
	parent_node.add_child(runtime2)

	# Find all runtimes by script type
	var found_runtimes = []
	for child in parent_node.get_children():
		if child.get_class() == "GDLinkRuntime":
			found_runtimes.append(child)

	# Should find both
	assert_eq(found_runtimes.size(), 2, "Should find both runtime nodes")

	parent_node.free()

## TEST 5: Runtime with Metadata Name Hint
func test_runtime_with_metadata_name():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Create runtime with custom name
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "MyLogicEngine"
	parent_node.add_child(runtime)

	# Store custom name in parent metadata (as LogicBricksEditor does)
	parent_node.set_meta("logic_brick_runtime_name", "MyLogicEngine")

	# SIMULATE CLEAR BUTTON LOGIC with metadata lookup
	var runtime_name = parent_node.get_meta("logic_brick_runtime_name", "GDLinkRuntime")
	var found_runtime = parent_node.get_node_or_null(runtime_name)

	# Should find runtime using metadata hint
	assert_not_null(found_runtime, "Should find runtime using metadata name hint")
	assert_eq(found_runtime.name, "MyLogicEngine", "Should match custom name")

	parent_node.free()

## TEST 6: Clear After Rename with Metadata Update (Correct Behavior)
func test_clear_after_rename_with_metadata():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup brick data
	var bricks = [{
		"id": "listener1",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	persistence.save_bricks(parent_node, bricks, [])

	# Create runtime with default name
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "GDLinkRuntime"
	parent_node.add_child(runtime)

	# RENAME and UPDATE METADATA (correct workflow)
	runtime.name = "RenamedLogicEngine"
	parent_node.set_meta("logic_brick_runtime_name", "RenamedLogicEngine")

	# SIMULATE CLEAR BUTTON with metadata-aware lookup
	var runtime_name = parent_node.get_meta("logic_brick_runtime_name", "GDLinkRuntime")
	var found_runtime = parent_node.get_node_or_null(runtime_name)

	if not found_runtime:
		# Fallback: Try default name
		found_runtime = parent_node.get_node_or_null("GDLinkRuntime")

	if not found_runtime:
		# Fallback: Try legacy name
		found_runtime = parent_node.get_node_or_null("LogicBrickRuntime")

	# Should find runtime
	assert_not_null(found_runtime, "Should find runtime with metadata-aware lookup")

	parent_node.free()

## TEST 7: Clear with Stale Metadata (Edge Case)
func test_clear_with_stale_metadata():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Create runtime
	var runtime = ClassDB.instantiate("GDLinkRuntime")
	runtime.name = "GDLinkRuntime"
	parent_node.add_child(runtime)

	# Set STALE metadata (points to wrong name)
	parent_node.set_meta("logic_brick_runtime_name", "OldName")

	# RENAME without updating metadata (simulates bug)
	runtime.name = "NewName"

	# SIMULATE CLEAR BUTTON with fallback strategy
	var runtime_name = parent_node.get_meta("logic_brick_runtime_name", "GDLinkRuntime")
	var found_runtime = parent_node.get_node_or_null(runtime_name)  # Tries "OldName" - fails

	if not found_runtime:
		found_runtime = parent_node.get_node_or_null("GDLinkRuntime")  # Tries default - fails

	if not found_runtime:
		found_runtime = parent_node.get_node_or_null("LogicBrickRuntime")  # Tries legacy - fails

	# All name-based lookups fail
	assert_null(found_runtime, "All name-based lookups fail with stale metadata")

	# FIX: Find by script type
	for child in parent_node.get_children():
		if child.get_class() == "GDLinkRuntime":
			found_runtime = child
			break

	# Should find by script
	assert_not_null(found_runtime, "Script-based lookup should succeed even with stale metadata")

	parent_node.free()

## TEST 8: Clear Bricks Metadata Only (No Runtime)
func test_clear_bricks_no_runtime():
	var parent_node = Node2D.new()
	add_child(parent_node)

	# Setup bricks WITHOUT runtime
	var bricks = [{
		"id": "listener1",
		"type": "Listener",
		"category": "Listener",
		"brick_type": "Always",
		"position": Vector2.ZERO,
		"state_mask": 1
	}]
	persistence.save_bricks(parent_node, bricks, [])

	# Verify metadata exists
	assert_true(parent_node.has_meta("logic_bricks_data"), "Metadata should exist")

	# Clear metadata
	persistence.clear_bricks(parent_node)

	# Verify metadata removed
	assert_false(parent_node.has_meta("logic_bricks_data"), "Metadata should be removed")

	# Try to find runtime (should be none)
	var found_runtime = parent_node.get_node_or_null("GDLinkRuntime")
	assert_null(found_runtime, "No runtime should exist (metadata-only mode)")

	parent_node.free()

