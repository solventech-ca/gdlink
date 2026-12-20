@tool
extends RefCounted

## VisualDebug Helper
## Provides on-screen feedback for Logic Bricks (Console & Speech Bubbles)

static var visible_to_human: bool = false  # Hidden by default, toggle via in-game button
const CONSOLE_NAME = "VisualDebugConsole"

static var _cached_console: CanvasLayer = null
static var _last_log_times: Dictionary = {} # { message: last_time_msec }
const LOG_THROTTLE_MS = 500 # Don't repeat same message within 500ms

# Drawing Colors
const COLOR_RAY_MISS = Color(1, 0, 0, 0.5)
const COLOR_RAY_HIT = Color(0, 1, 0, 0.8)
const COLOR_CONE_MISS = Color(1, 0.5, 0, 0.3)
const COLOR_CONE_HIT = Color(0, 1, 0.5, 0.5)


static func add_log(context: Node, message: String) -> void:
	if not visible_to_human: return

	# Throttle duplicate messages
	var current_time = Time.get_ticks_msec()
	if _last_log_times.has(message):
		if current_time - _last_log_times[message] < LOG_THROTTLE_MS:
			return # Skip this log, too soon
	_last_log_times[message] = current_time

	# Clean old entries periodically (prevent memory leak)
	if _last_log_times.size() > 100:
		var keys_to_remove = []
		for key in _last_log_times:
			if current_time - _last_log_times[key] > 5000:
				keys_to_remove.append(key)
		for key in keys_to_remove:
			_last_log_times.erase(key)

	if not is_instance_valid(context) or not context.is_inside_tree(): return

	var tree = context.get_tree()
	if not tree: return
	var root = tree.root

	# Check cache first (fastest)
	if is_instance_valid(_cached_console):
		if _cached_console.has_method("add_log"):
			_cached_console.add_log(message)
		return

	# Check tree (if cache was lost/invalidated)
	var console = root.find_child(CONSOLE_NAME, false, false)
	if console:
		_cached_console = console
	else:
		# Create new and cache IMMEDIATELY (prevents race condition in deferred add)
		console = _create_console(root)
		if is_instance_valid(console):
			_cached_console = console
		else:
			return # Safety: failed to create console

	if is_instance_valid(console) and console.has_method("add_log"):
		console.add_log(message)

static var _active_bubbles: Dictionary = {} # { instance_id: [bubble_node, ...] }

static func _prune_bubbles(target_id: int):
	if _active_bubbles.has(target_id):
		var list = _active_bubbles[target_id]
		var next_list = []
		for b in list:
			if is_instance_valid(b): next_list.append(b)
		_active_bubbles[target_id] = next_list

static var _last_bubble_times: Dictionary = {} # { "target_id:message": time_msec }

static func bubble(target: Node, message: String, duration: float = 4.0) -> void:
	if not visible_to_human: return
	if not is_instance_valid(target) or not target.is_inside_tree(): return

	# Also log to the console
	add_log(target, message)

	# Throttle identical messages (e.g. continuous executors)
	var current_time = Time.get_ticks_msec()
	var throttle_key = str(target.get_instance_id()) + ":" + message

	if _last_bubble_times.has(throttle_key):
		var last_time = _last_bubble_times[throttle_key]
		if current_time - last_time < 500: # 500ms throttle
			return

	_last_bubble_times[throttle_key] = current_time

	if target is Node3D:
		_create_bubble_3d(target, message, duration)
	elif target is Node2D:
		_create_bubble_2d(target, message, duration)
	elif target is Control:
		_create_bubble_control(target, message, duration)

const VisualDebugConsole = preload("res://addons/gdlink/editor/runtime/visual_debug_console.gd")

static func _create_console(root: Node) -> CanvasLayer:
	var console = VisualDebugConsole.new()
	console.name = CONSOLE_NAME
	console.layer = 128

	# Defer adding to tree to avoid "Parent is busy" errors
	root.call_deferred("add_child", console)
	return console

static func _create_bubble_3d(target: Node3D, message: String, duration: float) -> void:
	var target_id = target.get_instance_id()
	_prune_bubbles(target_id)

	# Shift existing bubbles up
	if _active_bubbles.has(target_id):
		for b in _active_bubbles[target_id]:
			if is_instance_valid(b):
				var tween = b.create_tween()
				tween.tween_property(b, "position", b.position + Vector3(0, 0.6, 0), 0.2)

	var bubble = Label3D.new()
	bubble.text = message
	bubble.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	bubble.no_depth_test = true
	bubble.fixed_size = false  # Scale with distance
	bubble.font_size = 24
	bubble.pixel_size = 0.005  # Much smaller
	bubble.outline_render_priority = 10
	bubble.render_priority = 100
	bubble.modulate = Color(1, 1, 0)
	bubble.position = Vector3(0, 1.0, 0)

	target.add_child(bubble)

	if not _active_bubbles.has(target_id): _active_bubbles[target_id] = []
	_active_bubbles[target_id].append(bubble)

	var tween = bubble.create_tween()
	# DO NOT tween position over 'duration' - it fights with stacking shift
	# Just fade out
	tween.tween_property(bubble, "modulate:a", 0.0, 0.5).set_ease(Tween.EASE_IN).set_delay(duration)
	tween.tween_callback(bubble.queue_free)

static func _create_bubble_2d(target: Node2D, message: String, duration: float) -> void:
	var target_id = target.get_instance_id()
	_prune_bubbles(target_id)

	# Shift existing bubbles up (negative Y)
	if _active_bubbles.has(target_id):
		for b in _active_bubbles[target_id]:
			if is_instance_valid(b):
				var tween = b.create_tween()
				tween.tween_property(b, "position", b.position + Vector2(0, -45), 0.2)

	var bubble = Label.new()
	bubble.text = message
	bubble.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	bubble.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM
	# 2D: LabelSettings keep the text at 24px
	var settings = LabelSettings.new()
	settings.font_size = 24
	settings.font_color = Color(1, 1, 0)
	settings.outline_color = Color(0, 0, 0)
	settings.outline_size = 4
	bubble.label_settings = settings
	# Center adjustment (Node2D origin is usually center, but we approximate)
	bubble.grow_horizontal = Control.GROW_DIRECTION_BOTH
	bubble.position = Vector2(0, -90) # Higher offset for visibility
	bubble.z_index = 4096 # draw on top
	bubble.mouse_filter = Control.MOUSE_FILTER_IGNORE

	target.add_child(bubble)

	if not _active_bubbles.has(target_id): _active_bubbles[target_id] = []
	_active_bubbles[target_id].append(bubble)

	var tween = bubble.create_tween()
	# DO NOT tween position over 'duration' - it fights with stacking shift
	tween.tween_property(bubble, "modulate:a", 0.0, 0.5).set_ease(Tween.EASE_IN).set_delay(duration)
	tween.tween_callback(bubble.queue_free)

static func _create_bubble_control(target: Control, message: String, duration: float) -> void:
	var target_id = target.get_instance_id()
	_prune_bubbles(target_id)

	# Shift existing bubbles up (negative Y)
	if _active_bubbles.has(target_id):
		for b in _active_bubbles[target_id]:
			if is_instance_valid(b):
				var tween = b.create_tween()
				tween.tween_property(b, "position", b.position + Vector2(0, -45), 0.2)

	var bubble = Label.new()
	bubble.text = message
	bubble.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	# 2D: LabelSettings keep the text at 24px
	var settings = LabelSettings.new()
	settings.font_size = 24
	settings.font_color = Color(1, 1, 0)
	settings.outline_color = Color(0, 0, 0)
	settings.outline_size = 4
	bubble.label_settings = settings
	# Center adjustment
	bubble.grow_horizontal = Control.GROW_DIRECTION_BOTH
	bubble.position = Vector2(target.size.x / 2, -70)

	target.add_child(bubble)

	if not _active_bubbles.has(target_id): _active_bubbles[target_id] = []
	_active_bubbles[target_id].append(bubble)

	var tween = bubble.create_tween()
	# DO NOT tween position over 'duration' - it fights with stacking shift
	tween.tween_property(bubble, "modulate:a", 0.0, 0.5).set_ease(Tween.EASE_IN).set_delay(duration)
	tween.tween_callback(bubble.queue_free)
