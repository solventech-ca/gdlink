@tool
extends RefCounted
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## Visual Debug presentation.
## Owns the live pulses (brick and connection styles, decay), the coalesced remote events, Flow Sweep (design preview
## from GDLinkEditorGraph, live steps from game events, timing and drawing), the Debug menu and its preferences.
## The debugger plugin keeps sessions and transport; the editor keeps graph identity and calls in through the
## entry points it forwards (apply_remote_visual_debug_events, notify_debug_session_stopped, focus changes).
## Dependencies are explicit (setup): the GraphEdit, the editor plugin, and three providers for the selected
## bricks, the selected object and whether the panel is shown. It never edits graph records.

enum FlowSweepMode { AUTO, DESIGN, LIVE }
const FLOW_SWEEP_DEFAULT_STEP_SECONDS := 0.5
const FLOW_SWEEP_QUEUE_LIMIT := 120
const FLOW_SWEEP_PREVIEW_LOOP_PAUSE_SECONDS := 1.0
const FLOW_SWEEP_CONNECTION_STEP_RATIO := 0.45
const VISUAL_DEBUG_PULSE_SECONDS := 0.55

var graph_edit: GraphEdit = null
var editor_plugin = null
var _selected_bricks_provider: Callable
var _selected_object_provider: Callable
var _shown_provider: Callable

var visual_debug_enabled: bool = false
var debug_popup: PopupPanel = null
var _debug_menu_button: Button = null
var _visual_debug_button: Button = null
var _visual_debug_scene_option: OptionButton = null
var _visual_debug_launch_mode: int = 0  # 0 = current scene, 1 = main scene
var _flow_sweep_enabled: bool = false
var _flow_sweep_button: CheckBox = null
var _flow_sweep_mode_option: OptionButton = null
var _flow_sweep_speed_option: OptionButton = null
var _flow_sweep_mode: int = FlowSweepMode.AUTO
var _flow_sweep_step_seconds: float = 0.5
var _flow_sweep_queue: Array = []
var _flow_sweep_active_bricks: Dictionary = {}
var _flow_sweep_active_connections: Array = []
var _flow_sweep_elapsed: float = 0.0
var _flow_sweep_active_step_seconds: float = 0.5
var _flow_sweep_preview_pause: float = 0.0
var _flow_sweep_design_dirty: bool = true
# Remote events are coalesced here and flushed once per editor frame so the per-frame
# repaint cost stays bounded (one restyle per brick/connection) no matter how many events
# arrive — this is what keeps the visualization real-time instead of degrading over time.
var _remote_vd_pending_bricks: Dictionary = {}
var _remote_vd_pending_conns: Dictionary = {}
var _visual_debug_brick_pulses: Dictionary = {}
var _visual_debug_connection_pulses: Dictionary = {}
var _visual_debug_original_styles: Dictionary = {}

func setup(p_graph_edit: GraphEdit, p_editor_plugin, selected_bricks_provider: Callable,
		selected_object_provider: Callable,
		shown_provider: Callable) -> void:
	graph_edit = p_graph_edit
	editor_plugin = p_editor_plugin
	_selected_bricks_provider = selected_bricks_provider
	_selected_object_provider = selected_object_provider
	_shown_provider = shown_provider

func _selected_bricks() -> Array:
	return _selected_bricks_provider.call() if _selected_bricks_provider.is_valid() else []

func _selected_object():
	return _selected_object_provider.call() if _selected_object_provider.is_valid() else null

func _is_shown() -> bool:
	return bool(_shown_provider.call()) if _shown_provider.is_valid() else false

## Per editor frame while the panel is shown: in-editor events, coalesced remote events, pulse decay, Flow Sweep.
func process(delta: float) -> void:
	_poll_visual_debug_events()
	_flush_remote_visual_debug_pulses()
	_update_visual_debug_pulses(delta)
	_update_flow_sweep(delta)

## The shown graph changed (load, edit, layout): the design preview is rebuilt on the next sweep.
func invalidate_flow_sweep() -> void:
	_flow_sweep_design_dirty = true
	_clear_flow_sweep()

func _on_visual_debug_toggled(enabled: bool) -> void:
	visual_debug_enabled = enabled
	_refresh_debug_menu_button()
	_clear_visual_debug_pulses()
	_flow_sweep_design_dirty = true
	# In-editor runtime path (a runtime running inside the editor).
	var runtime = _get_active_visual_debug_runtime()
	if runtime and runtime.has_method("set_visual_debug_enabled"):
		runtime.set_visual_debug_enabled(enabled)
	# One button does both — arm visual debug AND launch/stop the real game.
	# The GDLinkDebuggerPlugin reads visual_debug_enabled when the session starts and sends
	# "gdlink_debug:enable" to the game, which then streams events back here for live pulsing.
	var ei = _get_editor_interface()
	if not ei:
		return
	if enabled:
		if ei.is_playing_scene():
			editor_plugin.enable_live_visual_debug()
		else:
			if _visual_debug_launch_mode == 1:
				ei.play_main_scene()
			elif ei.get_edited_scene_root():
				ei.play_current_scene()
			else:
				ei.play_main_scene()
	else:
		if ei.is_playing_scene():
			ei.stop_playing_scene()

func _on_visual_debug_scene_option_selected(index: int) -> void:
	_visual_debug_launch_mode = index
	_save_visual_debug_prefs()

func _on_flow_sweep_toggled(enabled: bool) -> void:
	_flow_sweep_enabled = enabled
	_flow_sweep_design_dirty = true
	if not enabled:
		_clear_flow_sweep()
	_save_visual_debug_prefs()

func _on_flow_sweep_mode_selected(index: int) -> void:
	_flow_sweep_mode = index
	_flow_sweep_design_dirty = true
	_clear_flow_sweep()
	_save_visual_debug_prefs()

func _on_flow_sweep_speed_selected(index: int) -> void:
	if not _flow_sweep_speed_option:
		return
	var selected_id := _flow_sweep_speed_option.get_item_id(index)
	match selected_id:
		25:
			_flow_sweep_step_seconds = 0.25
		100:
			_flow_sweep_step_seconds = 1.0
		_:
			_flow_sweep_step_seconds = FLOW_SWEEP_DEFAULT_STEP_SECONDS
	_flow_sweep_elapsed = 0.0
	_flow_sweep_active_step_seconds = _flow_sweep_step_seconds
	_save_visual_debug_prefs()

func _save_visual_debug_prefs() -> void:
	var ei = _get_editor_interface()
	if ei and ei.has_method("get_editor_settings"):
		ei.get_editor_settings().set_project_metadata("gdlink", "visual_debug_launch_mode", _visual_debug_launch_mode)
		ei.get_editor_settings().set_project_metadata("gdlink", "flow_sweep_enabled", _flow_sweep_enabled)
		ei.get_editor_settings().set_project_metadata("gdlink", "flow_sweep_mode", _flow_sweep_mode)
		ei.get_editor_settings().set_project_metadata("gdlink", "flow_sweep_step_seconds", _flow_sweep_step_seconds)

func _load_visual_debug_prefs() -> void:
	var ei = _get_editor_interface()
	if ei and ei.has_method("get_editor_settings"):
		_visual_debug_launch_mode = int(ei.get_editor_settings().get_project_metadata("gdlink", "visual_debug_launch_mode",
				0))
		_flow_sweep_enabled = bool(ei.get_editor_settings().get_project_metadata("gdlink", "flow_sweep_enabled", false))
		_flow_sweep_mode = int(ei.get_editor_settings().get_project_metadata("gdlink", "flow_sweep_mode", FlowSweepMode.AUTO))
		_flow_sweep_step_seconds = float(ei.get_editor_settings().get_project_metadata("gdlink", "flow_sweep_step_seconds",
				FLOW_SWEEP_DEFAULT_STEP_SECONDS))
		if _flow_sweep_mode < FlowSweepMode.AUTO or _flow_sweep_mode > FlowSweepMode.LIVE:
			_flow_sweep_mode = FlowSweepMode.AUTO
		if not (_flow_sweep_step_seconds in [0.25, 0.5, 1.0]):
			_flow_sweep_step_seconds = FLOW_SWEEP_DEFAULT_STEP_SECONDS

func _get_editor_interface():
	if editor_plugin and editor_plugin.has_method("get_editor_interface"):
		return editor_plugin.get_editor_interface()
	return null

func get_visual_debug_focus_bricks() -> Array:
	# The brick ids (GraphNode names) in the currently shown graph. The game matches these
	# against each runtime's own bricks so only the runtime that owns this graph emits —
	# robust to scene nesting, prefab instancing, and which editor tab was used.
	var ids: Array = []
	if not graph_edit:
		return ids
	for child in graph_edit.get_children():
		if child is GraphNode:
			ids.append(str(child.name))
	return ids

func _notify_visual_debug_focus_changed() -> void:
	_flow_sweep_design_dirty = true
	_clear_flow_sweep()
	# Live re-focus: when the shown graph changes while a game is running, tell it to switch
	# debug to the newly viewed graph — no restart needed.
	if not visual_debug_enabled:
		return
	if editor_plugin and editor_plugin.has_method("broadcast_visual_debug_focus"):
		editor_plugin.broadcast_visual_debug_focus(get_visual_debug_focus_bricks())

func notify_debug_session_stopped() -> void:
	# Called by GDLinkDebuggerPlugin when the game session ends, so the toolbar button
	# reflects reality (e.g. the user pressed the editor's own Stop button).
	if not visual_debug_enabled:
		return
	visual_debug_enabled = false
	_flow_sweep_design_dirty = true
	_clear_visual_debug_pulses()
	if _visual_debug_button and is_instance_valid(_visual_debug_button):
		_visual_debug_button.set_pressed_no_signal(false)
	_refresh_debug_menu_button()

func _get_active_visual_debug_runtime():
	if not _selected_object():
		return null
	var runtime_name = _selected_object().get_meta("logic_brick_runtime_name", "GDLinkRuntime")
	var runtime_node = _selected_object().get_node_or_null(NodePath(str(runtime_name)))
	if runtime_node:
		return runtime_node
	return _selected_object().get_node_or_null("GDLinkRuntime")

func _poll_visual_debug_events() -> void:
	if not visual_debug_enabled:
		return
	var runtime = _get_active_visual_debug_runtime()
	if not runtime or not runtime.has_method("consume_visual_debug_events"):
		return
	var events: Array = runtime.consume_visual_debug_events()
	for event in events:
		if event is Dictionary:
			_apply_visual_debug_event(event)

func apply_remote_visual_debug_events(events: Array) -> void:
	# Entry point for events arriving from a live game process via the
	# GDLinkDebuggerPlugin remote bridge. Reuses the same pulse machinery as the in-editor path.
	# Skip when the panel is hidden so we never leave pulses applied without a decay pass
	# (_update_visual_debug_pulses only runs while the panel is visible).
	if not visual_debug_enabled:
		return
	if not _is_shown():
		return
	# Coalesce: keep only the latest color per brick / per connection. Applied once per frame
	# by _flush_remote_visual_debug_pulses() so repaint cost never scales with event volume.
	for event in events:
		if not (event is Dictionary):
			continue
		_queue_flow_sweep_event(event)
		var color := _visual_debug_event_color(event)
		var brick_id := _shown_brick_id(str(event.get("brick_id", "")), event)
		if not brick_id.is_empty():
			_remote_vd_pending_bricks[brick_id] = color
		var source_id := _shown_brick_id(str(event.get("source_brick_id", "")), event)
		var target_id := _shown_brick_id(str(event.get("target_brick_id", "")), event)
		if not source_id.is_empty() and not target_id.is_empty():
			_remote_vd_pending_conns["%s|%s" % [source_id, target_id]] = {"s": source_id, "t": target_id, "c": color}

func _flush_remote_visual_debug_pulses() -> void:
	if _remote_vd_pending_bricks.is_empty() and _remote_vd_pending_conns.is_empty():
		return
	for brick_id in _remote_vd_pending_bricks:
		_pulse_visual_debug_brick(brick_id, _remote_vd_pending_bricks[brick_id])
	for key in _remote_vd_pending_conns:
		var c: Dictionary = _remote_vd_pending_conns[key]
		_pulse_visual_debug_connection(str(c.get("s", "")), str(c.get("t", "")), c.get("c", Color.WHITE))
	_remote_vd_pending_bricks.clear()
	_remote_vd_pending_conns.clear()

func _apply_visual_debug_event(event: Dictionary) -> void:
	_queue_flow_sweep_event(event)
	var color := _visual_debug_event_color(event)
	var brick_id := _shown_brick_id(str(event.get("brick_id", "")), event)
	var source_id := _shown_brick_id(str(event.get("source_brick_id", "")), event)
	var target_id := _shown_brick_id(str(event.get("target_brick_id", "")), event)
	if not brick_id.is_empty():
		_pulse_visual_debug_brick(brick_id, color)
	if not source_id.is_empty() and not target_id.is_empty():
		_pulse_visual_debug_connection(source_id, target_id, color)

## A Global brick runs as one brick, named after its lowest-State copy (GDLinkGraph.join_global); its pulse is shown on
## the copy in the State the game is in (the event's state_mask).
func _shown_brick_id(brick_id: String, event: Dictionary) -> String:
	if brick_id.is_empty() or not graph_edit or not event.has("state_mask"):
		return brick_id
	var brick := graph_edit.get_node_or_null(NodePath(brick_id)) as BrickNode
	if not brick or brick.global_group.is_empty():
		return brick_id
	var mask := int(event.state_mask)
	if int(brick.properties.get("state_mask", 1)) & mask:
		return brick_id
	for c in graph_edit.get_children():
		if c is BrickNode and c.global_group.get("group", "") == brick.global_group.get("group", "") \
				and c.global_group.get("member", "") == brick.global_group.get("member", "") \
				and int(c.properties.get("state_mask", 1)) & mask:
			return String(c.name)
	return brick_id

func _visual_debug_event_color(event: Dictionary) -> Color:
	var severity := str(event.get("severity", "info"))
	if severity == "error":
		return Color(1.0, 0.18, 0.18, 1.0)
	var category := str(event.get("category", ""))
	var event_name := str(event.get("event", ""))
	if category == "gate" and event_name == "blocked":
		return Color(1.0, 0.72, 0.20, 1.0)
	if category == "gate":
		return Color(0.25, 1.0, 0.42, 1.0)
	if category == "executor":
		return Color(0.35, 0.95, 1.0, 1.0)
	if category == "listener":
		return Color(0.30, 0.68, 1.0, 1.0)
	if category == "connection":
		return Color(0.75, 0.95, 1.0, 1.0)
	return Color(0.85, 0.85, 0.85, 1.0)

func _pulse_visual_debug_brick(brick_id: String, color: Color) -> void:
	if not graph_edit or brick_id.is_empty():
		return
	var brick := graph_edit.get_node_or_null(NodePath(brick_id)) as BrickNode
	if not brick:
		return
	_remember_visual_debug_original_style(brick_id, brick)
	_visual_debug_brick_pulses[brick_id] = {
		"remaining": VISUAL_DEBUG_PULSE_SECONDS,
		"color": color
	}
	_apply_visual_debug_brick_style(brick, color, 1.0)

func _pulse_visual_debug_connection(source_id: String, target_id: String, color: Color) -> void:
	var key := "%s|%s" % [source_id, target_id]
	_visual_debug_connection_pulses[key] = {
		"remaining": VISUAL_DEBUG_PULSE_SECONDS,
		"source": source_id,
		"target": target_id,
		"color": color
	}
	_set_visual_debug_connection_activity(source_id, target_id, 1.0)

func _update_visual_debug_pulses(delta: float) -> void:
	var expired_bricks: Array[String] = []
	for brick_id in _visual_debug_brick_pulses.keys():
		var pulse: Dictionary = _visual_debug_brick_pulses[brick_id]
		var remaining := float(pulse.get("remaining", 0.0)) - delta
		if remaining <= 0.0:
			expired_bricks.append(brick_id)
		else:
			pulse["remaining"] = remaining
			_visual_debug_brick_pulses[brick_id] = pulse
			var brick := graph_edit.get_node_or_null(NodePath(brick_id)) as BrickNode
			if brick:
				_apply_visual_debug_brick_style(brick, pulse.get("color", Color.WHITE), remaining / VISUAL_DEBUG_PULSE_SECONDS)
	for brick_id in expired_bricks:
		_visual_debug_brick_pulses.erase(brick_id)
		if _flow_sweep_active_bricks.has(brick_id):
			var brick := graph_edit.get_node_or_null(NodePath(brick_id)) as BrickNode
			if brick:
				_apply_visual_debug_brick_style(brick, _flow_sweep_color_for_step(_flow_sweep_active_bricks[brick_id]), 1.0)
		else:
			_restore_visual_debug_brick_style(brick_id)

	var expired_connections: Array[String] = []
	for key in _visual_debug_connection_pulses.keys():
		var pulse: Dictionary = _visual_debug_connection_pulses[key]
		var remaining := float(pulse.get("remaining", 0.0)) - delta
		# Hold the line's activity steady while the pulse is alive (set to full by
		# _pulse_visual_debug_connection) and only clear it on expiry. Ramping it down
		# every frame caused the line to flicker as new signals re-triggered it.
		if remaining <= 0.0:
			expired_connections.append(key)
			_set_visual_debug_connection_activity(str(pulse.get("source", "")), str(pulse.get("target", "")), 0.0)
		else:
			pulse["remaining"] = remaining
			_visual_debug_connection_pulses[key] = pulse
	for key in expired_connections:
		_visual_debug_connection_pulses.erase(key)

func _apply_visual_debug_brick_style(brick: BrickNode, color: Color, strength: float) -> void:
	# Translucent fill tint plus a colored border — the brick reads as "lit" without the
	# color going fully opaque over its contents (lower-alpha fill, not a hard recolor).
	# Keep the original border widths. GraphNode content is laid out from the StyleBox
	# margins, so changing border thickness makes labels and controls jump during pulses.
	var tint := clamp(0.34 * strength, 0.0, 1.0)
	var brick_id := str(brick.name)
	var original_styles: Dictionary = _visual_debug_original_styles.get(brick_id, {})
	var sweep_active := _flow_sweep_enabled and _flow_sweep_active_bricks.has(brick_id)
	var sweep_step: Dictionary = _flow_sweep_active_bricks.get(brick_id, {})
	var sweep_color := _flow_sweep_color_for_step(sweep_step) if sweep_active else color
	for stylebox_name in ["panel", "panel_selected"]:
		var base_style = original_styles.get(stylebox_name, brick.get_theme_stylebox(stylebox_name))
		var style: StyleBox = base_style.duplicate()
		if style is StyleBoxFlat:
			style.border_color = sweep_color if sweep_active else color
			style.bg_color = style.bg_color.lerp(color, tint)
			if sweep_active:
				style.bg_color = style.bg_color.lerp(sweep_color, 0.18)
			brick.add_theme_stylebox_override(stylebox_name, style)
	for title_name in ["titlebar", "titlebar_selected"]:
		var base_title_style = original_styles.get(title_name, brick.get_theme_stylebox(title_name))
		var tstyle: StyleBox = base_title_style.duplicate()
		if tstyle is StyleBoxFlat:
			var title_tint := sweep_color if sweep_active else color
			tstyle.bg_color = tstyle.bg_color.lerp(title_tint, tint)
			brick.add_theme_stylebox_override(title_name, tstyle)

func _remember_visual_debug_original_style(brick_id: String, brick: BrickNode) -> void:
	if _visual_debug_original_styles.has(brick_id):
		return
	_visual_debug_original_styles[brick_id] = {
		"panel": brick.get_theme_stylebox("panel").duplicate(),
		"panel_selected": brick.get_theme_stylebox("panel_selected").duplicate(),
		"titlebar": brick.get_theme_stylebox("titlebar").duplicate(),
		"titlebar_selected": brick.get_theme_stylebox("titlebar_selected").duplicate(),
	}

func _queue_flow_sweep_event(event: Dictionary) -> void:
	if not _flow_sweep_enabled or not _flow_sweep_live_active():
		return
	var step := _flow_sweep_step_from_event(event)
	if step.is_empty():
		return
	_append_flow_sweep_live_step(step)

func _flow_sweep_step_from_event(event: Dictionary) -> Dictionary:
	var category := str(event.get("category", ""))
	var event_name := str(event.get("event", ""))
	if category == "listener" and event_name != "fired":
		return {}
	if category == "gate" and not (event_name in ["passed", "blocked"]):
		return {}
	if category == "executor" and not (event_name in ["ran", "skipped"]):
		return {}
	if category == "connection" and event_name != "flow":
		return {}
	if not (category in ["listener", "gate", "executor", "connection"]):
		return {}
	var brick_id := str(event.get("brick_id", ""))
	var source_id := str(event.get("source_brick_id", ""))
	var target_id := str(event.get("target_brick_id", ""))
	if brick_id.is_empty() and category != "connection":
		return {}
	if category == "connection" and (source_id.is_empty() or target_id.is_empty()):
		return {}
	return {
		"source": "live",
		"tick": int(event.get("tick", -1)),
		"event_id": int(event.get("event_id", 0)),
		"category": category,
		"event": event_name,
		"brick_id": brick_id,
		"source_brick_id": source_id,
		"target_brick_id": target_id,
		"depth": int(event.get("details", {}).get("depth", 0)) if event.get("details", {}) is Dictionary else 0,
		"status": _flow_sweep_status_for_event(category, event_name)
	}

func _flow_sweep_status_for_event(category: String, event_name: String) -> String:
	if category == "listener" and event_name == "fired":
		return "fired"
	if category == "gate" and event_name == "passed":
		return "passed"
	if category == "gate" and event_name == "blocked":
		return "blocked"
	if category == "executor" and event_name == "ran":
		return "ran"
	if category == "executor" and event_name == "skipped":
		return "skipped"
	return "flow"

func _append_flow_sweep_live_step(step: Dictionary) -> void:
	var tick := int(step.get("tick", -1))
	var category := str(step.get("category", ""))
	var should_bucket_with_previous := category == "listener"
	if not _flow_sweep_queue.is_empty():
		var last_bucket: Array = _flow_sweep_queue.back()
		if should_bucket_with_previous and not last_bucket.is_empty():
			var last_step: Dictionary = last_bucket[0]
			if str(last_step.get("source", "")) == "live" and int(last_step.get("tick",
					-2)) == tick and str(last_step.get("category", "")) == "listener":
				last_bucket.append(step)
				_flow_sweep_queue[_flow_sweep_queue.size() - 1] = last_bucket
				return
	_flow_sweep_queue.append([step])
	while _flow_sweep_queue.size() > FLOW_SWEEP_QUEUE_LIMIT:
		_flow_sweep_queue.pop_front()

func _update_flow_sweep(delta: float) -> void:
	if not _flow_sweep_enabled or not graph_edit:
		return
	if (_flow_sweep_design_active() and (_flow_sweep_design_dirty or (_flow_sweep_queue.is_empty()
			and _flow_sweep_active_bricks.is_empty()))):
		if _flow_sweep_preview_pause > 0.0:
			_flow_sweep_preview_pause = max(0.0, _flow_sweep_preview_pause - delta)
			return
		_rebuild_flow_sweep_design_preview()
	_flow_sweep_elapsed += delta
	if _flow_sweep_active_bricks.is_empty() and _flow_sweep_active_connections.is_empty():
		_flow_sweep_elapsed = _flow_sweep_active_step_seconds
	if _flow_sweep_elapsed >= _flow_sweep_active_step_seconds:
		_clear_active_flow_sweep_bucket()
		if _flow_sweep_queue.is_empty():
			if _flow_sweep_design_active():
				_flow_sweep_preview_pause = FLOW_SWEEP_PREVIEW_LOOP_PAUSE_SECONDS
				_flow_sweep_design_dirty = true
			return
		var bucket: Array = _flow_sweep_queue.pop_front()
		_apply_flow_sweep_bucket(bucket)
		_flow_sweep_elapsed = 0.0
	_update_active_flow_sweep_bucket()

func _apply_flow_sweep_bucket(bucket: Array) -> void:
	_flow_sweep_active_bricks.clear()
	_flow_sweep_active_connections.clear()
	_flow_sweep_active_step_seconds = _flow_sweep_step_seconds
	for step in bucket:
		if not (step is Dictionary):
			continue
		var brick_id := str(step.get("brick_id", ""))
		var category := str(step.get("category", ""))
		if not brick_id.is_empty() and category != "connection":
			_flow_sweep_active_bricks[brick_id] = step
		var source_id := str(step.get("source_brick_id", ""))
		var target_id := str(step.get("target_brick_id", ""))
		if not source_id.is_empty() and not target_id.is_empty():
			var conn := {"source": source_id, "target": target_id}
			_flow_sweep_active_connections.append(conn)
			_set_visual_debug_connection_activity(source_id, target_id, 1.0)
		if category == "connection":
			_flow_sweep_active_step_seconds = max(0.08, _flow_sweep_step_seconds * FLOW_SWEEP_CONNECTION_STEP_RATIO)

func _update_active_flow_sweep_bucket() -> void:
	for brick_id in _flow_sweep_active_bricks.keys():
		var brick := graph_edit.get_node_or_null(NodePath(str(brick_id))) as BrickNode
		if not brick:
			continue
		_remember_visual_debug_original_style(str(brick_id), brick)
		var color := _flow_sweep_color_for_step(_flow_sweep_active_bricks[brick_id])
		if _visual_debug_brick_pulses.has(brick_id):
			color = _visual_debug_brick_pulses[brick_id].get("color", color)
		_apply_visual_debug_brick_style(brick, color, 1.0)

func _flow_sweep_color_for_step(step: Dictionary) -> Color:
	var source := str(step.get("source", "live"))
	var status := str(step.get("status", "possible"))
	var category := str(step.get("category", ""))
	if source == "design":
		if status == "terminal":
			return Color(1.0, 0.68, 0.24, 1.0)
		if category == "connection":
			return Color(0.95, 0.98, 1.0, 1.0)
		return Color(0.78, 0.82, 0.88, 1.0)
	if category == "connection":
		return Color(0.95, 0.98, 1.0, 1.0)
	if status == "passed":
		return Color(0.38, 1.0, 0.48, 1.0)
	if status == "blocked":
		return Color(1.0, 0.72, 0.20, 1.0)
	if status == "ran":
		return Color(0.35, 0.95, 1.0, 1.0)
	if status == "skipped":
		return Color(0.62, 0.68, 0.76, 1.0)
	return Color.WHITE

func _clear_active_flow_sweep_bucket() -> void:
	for conn in _flow_sweep_active_connections:
		if conn is Dictionary:
			_set_visual_debug_connection_activity(str(conn.get("source", "")), str(conn.get("target", "")), 0.0)
	for brick_id in _flow_sweep_active_bricks.keys():
		if not _visual_debug_brick_pulses.has(brick_id):
			_restore_visual_debug_brick_style(str(brick_id))
	_flow_sweep_active_bricks.clear()
	_flow_sweep_active_connections.clear()

func _clear_flow_sweep() -> void:
	_flow_sweep_queue.clear()
	_flow_sweep_elapsed = 0.0
	_flow_sweep_preview_pause = 0.0
	_clear_active_flow_sweep_bucket()

func _flow_sweep_live_active() -> bool:
	return _flow_sweep_mode == FlowSweepMode.LIVE or (_flow_sweep_mode == FlowSweepMode.AUTO and visual_debug_enabled)

func _flow_sweep_design_active() -> bool:
	return (_flow_sweep_mode == FlowSweepMode.DESIGN or (_flow_sweep_mode == FlowSweepMode.AUTO
			and not visual_debug_enabled))

func _rebuild_flow_sweep_design_preview() -> void:
	_flow_sweep_queue.clear()
	_clear_active_flow_sweep_bucket()
	_flow_sweep_design_dirty = false
	if not graph_edit:
		return
	# Design traversal is native (records in, steps out); timing and drawing stay here.
	var categories := {}
	for child in graph_edit.get_children():
		if child is GraphNode:
			categories[String(child.name)] = str(child.category)
	var selected := []
	for brick in _selected_bricks():
		if brick and is_instance_valid(brick):
			selected.append(String(brick.name))
	_flow_sweep_queue = GDLinkEditorGraph.flow_sweep_design_path(graph_edit.get_connection_list(), categories, selected,
			FLOW_SWEEP_QUEUE_LIMIT)

func _get_flow_sweep_selected_listener_roots() -> Array:
	var ids := []
	for brick in _selected_bricks():
		if brick and is_instance_valid(brick) and str(brick.category) == "Listener":
			ids.append(str(brick.name))
	return ids

func _restore_visual_debug_brick_style(brick_id: String) -> void:
	if not graph_edit or not _visual_debug_original_styles.has(brick_id):
		return
	var brick := graph_edit.get_node_or_null(NodePath(brick_id)) as BrickNode
	var styles: Dictionary = _visual_debug_original_styles[brick_id]
	if brick:
		for key in styles.keys():
			brick.add_theme_stylebox_override(str(key), styles[key].duplicate())
	_visual_debug_original_styles.erase(brick_id)

func _set_visual_debug_connection_activity(source_id: String, target_id: String, amount: float) -> void:
	if not graph_edit or not graph_edit.has_method("set_connection_activity"):
		return
	for conn in graph_edit.get_connection_list():
		if str(conn.from_node) == source_id and str(conn.to_node) == target_id:
			graph_edit.set_connection_activity(conn.from_node, conn.from_port, conn.to_node, conn.to_port, amount)

func _clear_visual_debug_pulses() -> void:
	_remote_vd_pending_bricks.clear()
	_remote_vd_pending_conns.clear()
	_clear_flow_sweep()
	for brick_id in _visual_debug_brick_pulses.keys():
		_restore_visual_debug_brick_style(str(brick_id))
	for key in _visual_debug_connection_pulses.keys():
		var pulse: Dictionary = _visual_debug_connection_pulses[key]
		_set_visual_debug_connection_activity(str(pulse.get("source", "")), str(pulse.get("target", "")), 0.0)
	_visual_debug_brick_pulses.clear()
	_visual_debug_connection_pulses.clear()

func _make_debug_menu_button() -> Button:
	var btn = Button.new()
	btn.name = "DebugButton"
	btn.tooltip_text = "Visual debug options"
	btn.focus_mode = Control.FOCUS_NONE
	btn.custom_minimum_size = Vector2(34, 28)
	btn.text = "Debug"
	var ladybug_icon = (load("res://addons/gdlink/editor/ladybug_debug.svg")
			if ResourceLoader.exists("res://addons/gdlink/editor/ladybug_debug.svg") else null)
	if ladybug_icon:
		btn.icon = ladybug_icon
		btn.text = ""
		btn.expand_icon = true
	_refresh_debug_menu_button(btn)
	return btn

func _refresh_debug_menu_button(btn: Button = null) -> void:
	if not btn:
		btn = _debug_menu_button
	if not btn or not is_instance_valid(btn):
		return
	var style = StyleBoxFlat.new()
	style.bg_color = Color(0.34, 0.08, 0.08, 0.95) if visual_debug_enabled else Color(0.18, 0.18, 0.18, 0.9)
	style.border_color = Color(1.0, 0.18, 0.12, 1.0) if visual_debug_enabled else Color(0.78, 0.1, 0.08, 1.0)
	style.set_border_width_all(2)
	style.set_corner_radius_all(5)
	btn.add_theme_stylebox_override("normal", style)
	var hover = style.duplicate()
	hover.bg_color = Color(0.46, 0.12, 0.1, 0.98) if visual_debug_enabled else Color(0.28, 0.2, 0.2, 0.95)
	btn.add_theme_stylebox_override("hover", hover)
	btn.add_theme_stylebox_override("pressed", hover)
	btn.add_theme_color_override("font_color", Color(1.0, 0.86, 0.84))
	btn.add_theme_color_override("icon_normal_color", Color(1.0, 0.18, 0.12, 1.0))
	btn.add_theme_color_override("icon_hover_color", Color(1.0, 0.38, 0.28, 1.0))

func _on_debug_pressed():
	if debug_popup and is_instance_valid(debug_popup) and debug_popup.visible:
		debug_popup.hide()
		return

	if debug_popup and is_instance_valid(debug_popup):
		debug_popup.queue_free()

	_load_visual_debug_prefs()
	debug_popup = PopupPanel.new()
	debug_popup.size = Vector2i(320, 190)

	var vbox = VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 8)
	vbox.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	vbox.offset_left = 10
	vbox.offset_top = 10
	vbox.offset_right = -10
	vbox.offset_bottom = -10

	var header = Label.new()
	header.text = "Debug"
	header.add_theme_font_size_override("font_size", 13)
	header.add_theme_color_override("font_color", Color(1.0, 0.75, 0.72))
	vbox.add_child(header)

	_visual_debug_button = Button.new()
	_visual_debug_button.name = "VisualDebugButton"
	_visual_debug_button.text = "Visual Debug"
	_visual_debug_button.tooltip_text = "Run the game with live visual debug and pulse bricks/connections in this graph."
	_visual_debug_button.toggle_mode = true
	_visual_debug_button.button_pressed = visual_debug_enabled
	_visual_debug_button.custom_minimum_size = Vector2(120, 26)
	_visual_debug_button.focus_mode = Control.FOCUS_NONE
	_visual_debug_button.toggled.connect(_on_visual_debug_toggled)
	vbox.add_child(_visual_debug_button)

	_flow_sweep_button = CheckBox.new()
	_flow_sweep_button.name = "FlowSweepButton"
	_flow_sweep_button.text = "Flow Sweep"
	_flow_sweep_button.tooltip_text = "Step a bright highlight through fired Listener -> Gate -> Executor events."
	_flow_sweep_button.focus_mode = Control.FOCUS_NONE
	_flow_sweep_button.button_pressed = _flow_sweep_enabled
	_flow_sweep_button.toggled.connect(_on_flow_sweep_toggled)
	vbox.add_child(_flow_sweep_button)

	var flow_options = HBoxContainer.new()
	flow_options.add_theme_constant_override("separation", 6)

	_flow_sweep_mode_option = OptionButton.new()
	_flow_sweep_mode_option.name = "FlowSweepModeOption"
	_flow_sweep_mode_option.tooltip_text = "Flow Sweep source."
	_flow_sweep_mode_option.focus_mode = Control.FOCUS_NONE
	_flow_sweep_mode_option.custom_minimum_size = Vector2(90, 26)
	_flow_sweep_mode_option.add_item("Auto", FlowSweepMode.AUTO)
	_flow_sweep_mode_option.add_item("Design", FlowSweepMode.DESIGN)
	_flow_sweep_mode_option.add_item("Live", FlowSweepMode.LIVE)
	_flow_sweep_mode_option.select(_flow_sweep_mode)
	_flow_sweep_mode_option.item_selected.connect(_on_flow_sweep_mode_selected)
	flow_options.add_child(_flow_sweep_mode_option)

	_flow_sweep_speed_option = OptionButton.new()
	_flow_sweep_speed_option.name = "FlowSweepSpeedOption"
	_flow_sweep_speed_option.tooltip_text = "Flow Sweep step speed."
	_flow_sweep_speed_option.focus_mode = Control.FOCUS_NONE
	_flow_sweep_speed_option.custom_minimum_size = Vector2(76, 26)
	_flow_sweep_speed_option.add_item("0.25s", 25)
	_flow_sweep_speed_option.add_item("0.5s", 50)
	_flow_sweep_speed_option.add_item("1.0s", 100)
	if is_equal_approx(_flow_sweep_step_seconds, 0.25):
		_flow_sweep_speed_option.select(0)
	elif is_equal_approx(_flow_sweep_step_seconds, 1.0):
		_flow_sweep_speed_option.select(2)
	else:
		_flow_sweep_speed_option.select(1)
	_flow_sweep_speed_option.item_selected.connect(_on_flow_sweep_speed_selected)
	flow_options.add_child(_flow_sweep_speed_option)

	_visual_debug_scene_option = OptionButton.new()
	_visual_debug_scene_option.name = "VisualDebugSceneOption"
	_visual_debug_scene_option.tooltip_text = "Scene to launch when Visual Debug starts."
	_visual_debug_scene_option.focus_mode = Control.FOCUS_NONE
	_visual_debug_scene_option.custom_minimum_size = Vector2(128, 26)
	_visual_debug_scene_option.add_item("Play: Current Scene", 0)
	_visual_debug_scene_option.add_item("Play: Main Scene", 1)
	_visual_debug_scene_option.select(_visual_debug_launch_mode)
	_visual_debug_scene_option.item_selected.connect(_on_visual_debug_scene_option_selected)
	flow_options.add_child(_visual_debug_scene_option)
	vbox.add_child(flow_options)

	debug_popup.add_child(vbox)

	var debug_btn = _debug_menu_button if _debug_menu_button and is_instance_valid(_debug_menu_button) else null
	if editor_plugin:
		editor_plugin.get_editor_interface().get_base_control().add_child(debug_popup)
	if debug_btn:
		var pos = debug_btn.get_screen_position()
		debug_popup.position = Vector2i(int(pos.x), int(pos.y + debug_btn.size.y + 4))
	debug_popup.popup()
