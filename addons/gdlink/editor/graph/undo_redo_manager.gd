## graph/undo_redo_manager.gd
## Per-node delta-based undo/redo system
##
## Usage:
##   var undo_mgr = UndoRedoManager.new()
##   undo_mgr.record_change("Create brick", state_before, state_after)
##   undo_mgr.undo()  # Returns state_before
##   undo_mgr.redo()  # Returns state_after

extends RefCounted

# === CONSTANTS ===
const DEFAULT_MAX_HISTORY = 10  ## Default undo steps — configurable via gdlink/editor/undo_history_limit

# === STORAGE ===
var _history: Array[Dictionary] = []  ## Change history (circular buffer)
var _current_index: int = -1  ## Current position (-1 = no history)
var _max_history: int = DEFAULT_MAX_HISTORY  ## Effective limit (set from ProjectSettings on init)
var _native_metadata = null

# === SIGNALS ===
signal history_changed(can_undo: bool, can_redo: bool)

## Read limit from ProjectSettings so the cap is always current
func _init() -> void:
	_max_history = ProjectSettings.get_setting("gdlink/editor/undo_history_limit", DEFAULT_MAX_HISTORY)
	if ClassDB.class_exists("GDLinkEditorMetadata"):
		_native_metadata = ClassDB.instantiate("GDLinkEditorMetadata")

## Record a state change
## @param description: Human-readable description ("Create brick", "Move brick", etc.)
## @param state_before: State before the change (can be partial, just what changed)
## @param state_after: State after the change (can be partial, just what changed)
func record_change(description: String, state_before: Dictionary, state_after: Dictionary) -> void:
	# Skip if nothing actually changed
	if _states_equal(state_before, state_after):
		return

	# Cut off future history if we're not at the end
	# (user did: undo, undo, then made new change → destroy redo path)
	if _current_index < _history.size() - 1:
		_history.resize(_current_index + 1)

	# Add new change
	var change = {
		"description": description,
		"state_before": state_before.duplicate(true),
		"state_after": state_after.duplicate(true),
		"timestamp": Time.get_unix_time_from_system()
	}
	_history.append(change)

	# Enforce circular buffer limit (keep newest N — configurable via gdlink/editor/undo_history_limit)
	if _history.size() > _max_history:
		_history.pop_front()
	else:
		_current_index += 1

	history_changed.emit(can_undo(), can_redo())


## Undo last change
## @return Dictionary: state_before to apply, or {} if nothing to undo
func undo() -> Dictionary:
	if not can_undo():
		return {}

	var change = _history[_current_index]
	_current_index -= 1
	history_changed.emit(can_undo(), can_redo())

	return change.state_before


## Redo next change
## @return Dictionary: state_after to apply, or {} if nothing to redo
func redo() -> Dictionary:
	if not can_redo():
		return {}

	_current_index += 1
	var change = _history[_current_index]
	history_changed.emit(can_undo(), can_redo())

	return change.state_after


## Check if undo is possible
func can_undo() -> bool:
	return _current_index >= 0


## Check if redo is possible
func can_redo() -> bool:
	return _current_index < _history.size() - 1


## Clear all history
func clear_history() -> void:
	_history.clear()
	_current_index = -1
	history_changed.emit(false, false)


## Get history size
func get_history_size() -> int:
	return _history.size()


## Get current position
func get_current_index() -> int:
	return _current_index


## Get description at index
func get_history_description(index: int) -> String:
	if index < 0 or index >= _history.size():
		return ""
	return _history[index].description


## Deep comparison of two states
func _states_equal(a: Dictionary, b: Dictionary) -> bool:
	return bool(_native_metadata.states_equal(a, b))
