extends "res://addons/gut/test.gd"

## Unit tests for graph/undo_redo_manager.gd v2.0
## Tests simplified record_change API, circular buffer, and state comparison logic
##
## Test Coverage:
## - Circular buffer overflow (configurable 10 item default)
## - Undo/redo chain operations
## - State comparison (duplicate detection)
## - History navigation
## - Signal emissions

var UndoRedoManager = preload("res://addons/gdlink/editor/graph/undo_redo_manager.gd")
var undo_manager: RefCounted

func before_each():
	"""Setup fresh UndoRedoManager before each test"""
	undo_manager = UndoRedoManager.new()

func after_each():
	"""Cleanup after each test"""
	undo_manager = null

# === BASIC RECORD CHANGE TESTS ===

func test_record_change_adds_to_history():
	"""Test that recording a change with different states adds to history"""
	undo_manager.record_change(
		"Move brick",
		{"brick_1": {"position": Vector2(0, 0)}},
		{"brick_1": {"position": Vector2(100, 100)}}
	)

	assert_eq(undo_manager.get_history_size(), 1, "History should contain 1 entry")
	assert_true(undo_manager.can_undo(), "Should be able to undo")

func test_record_identical_states_does_not_add_to_history():
	"""Test that recording identical before/after states doesn't create history entry"""
	var state = {"brick_1": {"property": "value"}}
	undo_manager.record_change("Edit property", state, state)

	assert_eq(undo_manager.get_history_size(), 0, "Identical states should not create history")

# === UNDO/REDO CHAIN TESTS ===

func test_undo_returns_before_state():
	"""Test that undo returns the 'before' state"""
	undo_manager.record_change(
		"Move brick",
		{"brick_1": {"position": Vector2(0, 0)}},
		{"brick_1": {"position": Vector2(100, 100)}}
	)

	var restored_state = undo_manager.undo()

	assert_eq(restored_state["brick_1"]["position"], Vector2(0, 0), "Undo should return before state")

func test_redo_returns_after_state():
	"""Test that redo returns the 'after' state"""
	undo_manager.record_change(
		"Move brick",
		{"brick_1": {"position": Vector2(0, 0)}},
		{"brick_1": {"position": Vector2(100, 100)}}
	)

	undo_manager.undo()
	var restored_state = undo_manager.redo()

	assert_eq(restored_state["brick_1"]["position"], Vector2(100, 100), "Redo should return after state")

func test_undo_redo_chain():
	"""Test complex undo/redo chain: 10 operations -> undo 5 -> redo 3"""
	# Create 10 operations
	for i in range(10):
		undo_manager.record_change(
			"Move %d" % i,
			{"brick_1": {"position": Vector2(i * 10, 0)}},
			{"brick_1": {"position": Vector2(i * 10 + 10, 0)}}
		)

	assert_eq(undo_manager.get_history_size(), 10, "Should have 10 history entries")
	assert_eq(undo_manager.get_current_index(), 9, "Current index should be 9")

	# Undo 5 times
	for i in range(5):
		undo_manager.undo()

	assert_eq(undo_manager.get_current_index(), 4, "Current index should be 4 after 5 undos")
	assert_true(undo_manager.can_undo(), "Should still be able to undo")
	assert_true(undo_manager.can_redo(), "Should be able to redo")

	# Redo 3 times
	for i in range(3):
		undo_manager.redo()

	assert_eq(undo_manager.get_current_index(), 7, "Current index should be 7 after 3 redos")

func test_new_action_after_undo_clears_future():
	"""Test that performing a new action after undo clears future history"""
	# Create 3 operations
	for i in range(3):
		undo_manager.record_change(
			"Move %d" % i,
			{"brick_1": {"position": Vector2(i, 0)}},
			{"brick_1": {"position": Vector2(i + 1, 0)}}
		)

	assert_eq(undo_manager.get_history_size(), 3, "Should have 3 entries")

	# Undo twice
	undo_manager.undo()
	undo_manager.undo()
	assert_eq(undo_manager.get_current_index(), 0, "Current index should be 0")

	# Perform new action
	undo_manager.record_change(
		"Delete brick",
		{"brick_1": {"exists": true}},
		{"brick_1": {"exists": false}}
	)

	assert_eq(undo_manager.get_history_size(), 2, "Future history should be cleared, only 2 entries remain")
	assert_false(undo_manager.can_redo(), "Should not be able to redo after new action")

# === CIRCULAR BUFFER TESTS ===

func test_circular_buffer_overflow():
	"""Test that history is limited to the configured default history size"""
	# Create 100 operations
	for i in range(100):
		undo_manager.record_change(
			"Move %d" % i,
			{"brick_%d" % i: {"position": Vector2(i, 0)}},
			{"brick_%d" % i: {"position": Vector2(i + 1, 0)}}
		)

	assert_eq(undo_manager.get_history_size(), 10, "History should be limited to the default 10 entries")
	assert_eq(undo_manager.get_current_index(), 9, "Current index should be 9 (last slot)")

	# Verify oldest entry was discarded
	var first_description = undo_manager.get_history_description(0)
	assert_ne(first_description, "Move 0", "Oldest entry should have been discarded")
	assert_eq(first_description, "Move 90", "First entry should now be 'Move 90' (100-10=90)")

func test_circular_buffer_undo_after_overflow():
	"""Test that undo still works correctly after circular buffer overflow"""
	# Fill buffer beyond capacity
	for i in range(70):
		undo_manager.record_change(
			"Move %d" % i,
			{"brick_1": {"value": i}},
			{"brick_1": {"value": i + 1}}
		)

	# Undo 10 times
	for i in range(10):
		var state = undo_manager.undo()
		assert_ne(state, {}, "Undo should return valid state")

	assert_eq(undo_manager.get_current_index(), -1, "Index should be -1 after undoing all 10 retained entries")
	assert_false(undo_manager.can_undo(), "No more undo entries should remain after undoing the retained buffer")

# === STATE COMPARISON TESTS ===

func test_state_comparison_detects_different_keys():
	"""Test that state comparison detects different keys"""
	undo_manager.record_change(
		"Create brick",
		{"brick_1": {"pos": Vector2(0, 0)}},
		{"brick_1": {"pos": Vector2(0, 0)}, "brick_2": {"pos": Vector2(10, 10)}}
	)

	assert_eq(undo_manager.get_history_size(), 1, "Different keys should create history entry")

func test_state_comparison_detects_different_values():
	"""Test that state comparison detects different property values"""
	undo_manager.record_change(
		"Edit property",
		{"brick_1": {"enabled": true}},
		{"brick_1": {"enabled": false}}
	)

	assert_eq(undo_manager.get_history_size(), 1, "Different values should create history entry")

func test_deep_dictionary_comparison():
	"""Test that nested dictionaries are compared correctly"""
	var before_state = {
		"brick_1": {
			"properties": {
				"state_mask": 1,
				"nested": {"value": 10}
			}
		}
	}

	var after_state = {
		"brick_1": {
			"properties": {
				"state_mask": 1,
				"nested": {"value": 20}  # Different nested value
			}
		}
	}

	undo_manager.record_change("Edit nested property", before_state, after_state)

	assert_eq(undo_manager.get_history_size(), 1, "Nested dictionary changes should be detected")

func test_array_comparison():
	"""Test that arrays in state are compared correctly"""
	var before_state = {
		"_connections": [
			{"from": "brick_1", "to": "brick_2"}
		]
	}

	var after_state = {
		"_connections": [
			{"from": "brick_1", "to": "brick_2"},
			{"from": "brick_2", "to": "brick_3"}
		]
	}

	undo_manager.record_change("Add connection", before_state, after_state)

	assert_eq(undo_manager.get_history_size(), 1, "Array changes should be detected")

# === HISTORY NAVIGATION TESTS ===

func test_can_undo_when_history_empty():
	"""Test that can_undo returns false when history is empty"""
	assert_false(undo_manager.can_undo(), "Should not be able to undo with empty history")

func test_can_redo_when_at_latest():
	"""Test that can_redo returns false when at latest state"""
	undo_manager.record_change(
		"Move brick",
		{"brick_1": {"pos": Vector2(0, 0)}},
		{"brick_1": {"pos": Vector2(10, 10)}}
	)

	assert_false(undo_manager.can_redo(), "Should not be able to redo when at latest state")

func test_undo_when_empty_returns_empty_dict():
	"""Test that undo returns empty dict when nothing to undo"""
	var result = undo_manager.undo()
	assert_eq(result, {}, "Undo with empty history should return empty dict")

func test_redo_when_at_latest_returns_empty_dict():
	"""Test that redo returns empty dict when nothing to redo"""
	var result = undo_manager.redo()
	assert_eq(result, {}, "Redo when at latest should return empty dict")

# === CLEAR HISTORY TESTS ===

func test_clear_history_resets_state():
	"""Test that clear_history resets all state"""
	# Add some history
	for i in range(5):
		undo_manager.record_change(
			"Move %d" % i,
			{"brick_1": {"pos": Vector2(i, 0)}},
			{"brick_1": {"pos": Vector2(i + 1, 0)}}
		)

	undo_manager.clear_history()

	assert_eq(undo_manager.get_history_size(), 0, "History should be empty")
	assert_eq(undo_manager.get_current_index(), -1, "Current index should be -1")
	assert_false(undo_manager.can_undo(), "Should not be able to undo")
	assert_false(undo_manager.can_redo(), "Should not be able to redo")

# === HISTORY INSPECTION TESTS ===

func test_get_history_description():
	"""Test that get_history_description returns correct description"""
	undo_manager.record_change(
		"Create Listener Collision",
		{"brick_1": {"type": "listener"}},
		{"brick_1": {"type": "listener", "created": true}}
	)

	var description = undo_manager.get_history_description(0)
	assert_eq(description, "Create Listener Collision", "Description should match")

func test_history_changed_signal_on_record():
	"""Test that history_changed signal is emitted on record_change"""
	watch_signals(undo_manager)

	undo_manager.record_change(
		"Move brick",
		{"brick_1": {"pos": Vector2(0, 0)}},
		{"brick_1": {"pos": Vector2(10, 10)}}
	)

	assert_signal_emitted(undo_manager, "history_changed", "history_changed should emit on record")

# === EDGE CASE TESTS ===

func test_multiple_record_changes_create_separate_entries():
	"""Test that multiple record_change calls create separate history entries"""
	undo_manager.record_change(
		"Edit 1",
		{"brick_1": {"value": 1}},
		{"brick_1": {"value": 2}}
	)

	undo_manager.record_change(
		"Edit 2",
		{"brick_1": {"value": 2}},
		{"brick_1": {"value": 3}}
	)

	undo_manager.record_change(
		"Edit 3",
		{"brick_1": {"value": 3}},
		{"brick_1": {"value": 4}}
	)

	assert_eq(undo_manager.get_history_size(), 3, "Should have 3 separate history entries")

	# Undo back to first state
	undo_manager.undo()
	var state = undo_manager.undo()
	assert_eq(state["brick_1"]["value"], 2, "Second undo should return value 2")

	state = undo_manager.undo()
	assert_eq(state["brick_1"]["value"], 1, "Third undo should return value 1")

# === MEMORY AND PERFORMANCE TESTS ===

# === JSON EXPORT/IMPORT TESTS ===
