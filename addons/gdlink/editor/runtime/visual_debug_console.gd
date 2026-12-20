extends CanvasLayer

var container: MarginContainer
var scroll: ScrollContainer
var label: RichTextLabel
var _queue: Array = []
var toggle_button: Button
var main_container: Control

const PREF_KEY = "_debug_console_visible"

func _ready():

	# Check for saved preference
	var should_be_visible = _get_visibility_preference()

	# Root container for positioning
	main_container = VBoxContainer.new()
	main_container.name = "MainConsoleContainer"
	main_container.anchor_left = 0.75
	main_container.anchor_right = 1.0
	main_container.anchor_top = 0.0
	main_container.anchor_bottom = 1.0
	main_container.offset_left = 0
	main_container.offset_right = 0
	main_container.offset_top = 0
	main_container.offset_bottom = 0
	main_container.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(main_container)

	# Toggle button (always visible at top right)
	var button_container = HBoxContainer.new()
	button_container.alignment = BoxContainer.ALIGNMENT_END
	button_container.mouse_filter = Control.MOUSE_FILTER_IGNORE
	main_container.add_child(button_container)

	toggle_button = Button.new()
	toggle_button.text = "◀ HIDE" if should_be_visible else "▶ SHOW"
	toggle_button.custom_minimum_size = Vector2(80, 30)
	toggle_button.flat = false
	toggle_button.focus_mode = Control.FOCUS_NONE

	# Style the button
	var btn_style = StyleBoxFlat.new()
	btn_style.bg_color = Color(0, 0, 0, 0.8)
	btn_style.border_color = Color(0, 0.96, 1, 0.5)
	btn_style.border_width_left = 1
	btn_style.border_width_right = 1
	btn_style.border_width_top = 1
	btn_style.border_width_bottom = 1
	btn_style.corner_radius_top_left = 6
	btn_style.corner_radius_top_right = 6
	btn_style.corner_radius_bottom_left = 6
	btn_style.corner_radius_bottom_right = 6
	toggle_button.add_theme_stylebox_override("normal", btn_style)
	toggle_button.add_theme_stylebox_override("hover", btn_style)
	toggle_button.add_theme_stylebox_override("pressed", btn_style)
	toggle_button.add_theme_color_override("font_color", Color(0, 0.96, 1, 1))
	toggle_button.add_theme_font_size_override("font_size", 12)
	toggle_button.pressed.connect(_on_toggle_pressed)
	button_container.add_child(toggle_button)

	# Small margin from the right edge
	var right_spacer = Control.new()
	right_spacer.custom_minimum_size = Vector2(10, 0)
	right_spacer.mouse_filter = Control.MOUSE_FILTER_IGNORE
	button_container.add_child(right_spacer)

	# Margin Container for spacing (extra bottom margin for nav arrows)
	container = MarginContainer.new()
	container.add_theme_constant_override("margin_right", 10)  # Small margin from right edge
	container.add_theme_constant_override("margin_top", 50)  # Account for toggle button row
	container.add_theme_constant_override("margin_bottom", 120)
	container.size_flags_vertical = Control.SIZE_EXPAND_FILL
	container.mouse_filter = Control.MOUSE_FILTER_IGNORE
	main_container.add_child(container)

	# Translucent background (StyleBox)
	var bg_panel = PanelContainer.new()
	bg_panel.name = "ConsolePanel"
	bg_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var style = StyleBoxFlat.new()
	style.bg_color = Color(0, 0, 0, 0.7)
	style.corner_radius_top_right = 12
	style.corner_radius_bottom_right = 12
	style.border_width_right = 2
	style.border_width_top = 2
	style.border_color = Color(0, 0.96, 1, 0.3)
	bg_panel.add_theme_stylebox_override("panel", style)
	container.add_child(bg_panel)

	var inner_margin = MarginContainer.new()
	inner_margin.add_theme_constant_override("margin_left", 15)
	inner_margin.add_theme_constant_override("margin_right", 15)
	inner_margin.add_theme_constant_override("margin_top", 15)
	inner_margin.add_theme_constant_override("margin_bottom", 15)
	bg_panel.add_child(inner_margin)

	# Scroll Container
	scroll = ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_SHOW_NEVER
	inner_margin.add_child(scroll)

	label = RichTextLabel.new()
	label.bbcode_enabled = true
	label.scroll_active = true
	label.scroll_following = true
	label.fit_content = false
	label.mouse_filter = Control.MOUSE_FILTER_IGNORE
	label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	label.size_flags_vertical = Control.SIZE_EXPAND_FILL
	label.add_theme_font_size_override("normal_font_size", 14)
	scroll.add_child(label)

	# Apply initial visibility
	_apply_visibility(should_be_visible)

	# Flush queue
	for msg in _queue:
		_process_log(msg)
	_queue.clear()

func _get_visibility_preference() -> bool:
	# Command-line override
	if "--gdlink-show-console" in OS.get_cmdline_user_args():
		return true
	# If any brick has verbose enabled (visible_to_human set by _sync_visual_debug_from_bricks),
	# default to showing the console panel so the user sees output immediately
	var VisualDebugClass = load("res://addons/gdlink/editor/runtime/visual_debug.gd")
	if VisualDebugClass and VisualDebugClass.visible_to_human:
		return true
	# Check saved preference from GDLinkGlobals
	if not has_node("/root/GDLinkGlobals"):
		return false
	var globals = get_node("/root/GDLinkGlobals")
	if globals.has_method("has_variable") and globals.has_variable(PREF_KEY):
		return globals.get_variable(PREF_KEY)
	return false

func _set_visibility_preference(is_visible: bool) -> void:
	if not has_node("/root/GDLinkGlobals"):
		return
	var globals = get_node("/root/GDLinkGlobals")
	if globals.has_method("set_variable"):
		globals.set_variable(PREF_KEY, is_visible)

func _on_toggle_pressed():
	var current = container.visible
	var new_state = not current
	_apply_visibility(new_state)
	_set_visibility_preference(new_state)

func _apply_visibility(is_visible: bool):
	container.visible = is_visible
	toggle_button.text = "◀ HIDE" if is_visible else "▶ SHOW"
	# NOTE: Do NOT set VisualDebug.visible_to_human here.
	# visible_to_human is controlled by per-brick verbose flags via
	# GDLinkRuntime._sync_visual_debug_from_bricks(). The console
	# SHOW/HIDE button only toggles the panel — logs still accumulate
	# in the background so they appear when the user clicks SHOW.

func add_log(msg: String):
	if not is_instance_valid(label):
		_queue.append(msg)
		return
	_process_log(msg)

func _process_log(msg: String):
	var time = Time.get_time_string_from_system()

	# Styling based on content
	var color = "#ffffff"
	if "Listener:" in msg or "S: " in msg: color = "#4fc3f7"
	elif "Executor:" in msg or "A: " in msg: color = "#ffb74d"
	elif "Gate:" in msg or "C: " in msg: color = "#81c784"
	elif "Error" in msg: color = "#ef5350"

	label.append_text("[color=#888888][font_size=11]%s[/font_size][/color] [color=%s]%s[/color]\n" % [time, color, msg])

	if label.get_paragraph_count() > 100:
		var txt = label.text
		label.text = txt.substr(txt.find("\n") + 1)

