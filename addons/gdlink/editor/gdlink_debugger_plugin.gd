@tool
extends EditorDebuggerPlugin

## GDLink Runtime Visual Debugger — remote bridge.
##
## Carries structured LGE debug events from a live game process (launched from the editor)
## back to the GDLink editor graph for real-time brick/connection pulses. This is the editor
## half of the channel; the game half lives in the native GDLinkRuntime node
## (src/core/runtime_debug.cpp: register_message_capture + EngineDebugger.send_message).
## Registered/removed by plugin.gd in _enter_tree/_exit_tree.

const CAPTURE_PREFIX := "gdlink_debug"
const EVENTS_MESSAGE := "gdlink_debug:events"
const ENABLE_MESSAGE := "gdlink_debug:enable"
const DISABLE_MESSAGE := "gdlink_debug:disable"
const HELLO_MESSAGE := "gdlink_debug:hello"
const FOCUS_MESSAGE := "gdlink_debug:focus"

var panel: Control = null  # the LogicBricksEditor panel, set by plugin.gd

func _has_capture(capture: String) -> bool:
	return capture == CAPTURE_PREFIX

func _capture(message: String, data: Array, session_id: int) -> bool:
	if message == EVENTS_MESSAGE:
		if is_instance_valid(panel) and panel.has_method("apply_remote_visual_debug_events"):
			var events: Array = data[0] if data.size() > 0 and data[0] is Array else []
			panel.apply_remote_visual_debug_events(events)
		return true
	if message == HELLO_MESSAGE:
		# Game runtime announced readiness. If Visual Debug is armed, enable it now — this
		# is the race-free path (capture is guaranteed registered by the time hello is sent).
		if is_instance_valid(panel) and bool(panel.get("visual_debug_enabled")):
			var session := get_session(session_id)
			_enable_session(session)
		return true
	return false

func _setup_session(session_id: int) -> void:
	var session := get_session(session_id)
	if session == null:
		return
	session.started.connect(_on_session_started.bind(session_id))
	session.stopped.connect(_on_session_stopped.bind(session_id))

func _on_session_started(session_id: int) -> void:
	# If the user armed Visual Debug before launching, tell the game to start emitting.
	if not (is_instance_valid(panel) and panel.get("visual_debug_enabled")):
		return
	_enable_session(get_session(session_id))

func _enable_session(session: EditorDebuggerSession) -> void:
	if session:
		session.send_message(ENABLE_MESSAGE, [])
		session.send_message(FOCUS_MESSAGE, [_current_focus_bricks()])

func enable_active_sessions() -> void:
	for session: EditorDebuggerSession in get_sessions():
		if session.is_active():
			_enable_session(session)

func _on_session_stopped(session_id: int) -> void:
	for session: EditorDebuggerSession in get_sessions():
		if session != get_session(session_id) and session.is_active():
			return
	if is_instance_valid(panel) and panel.has_method("notify_debug_session_stopped"):
		panel.notify_debug_session_stopped()

func _current_focus_bricks() -> Array:
	if is_instance_valid(panel) and panel.has_method("get_visual_debug_focus_bricks"):
		return panel.get_visual_debug_focus_bricks()
	return []

func broadcast_focus(bricks: Array) -> void:
	# Live re-focus: called when the user selects a different graph while a game is running,
	# so debug switches to the newly viewed graph without restarting.
	# Godot reuses debugger sessions across play/stop. Query their current state.
	for session: EditorDebuggerSession in get_sessions():
		if session.is_active():
			session.send_message(FOCUS_MESSAGE, [bricks])
