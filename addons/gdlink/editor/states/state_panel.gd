@tool
extends PanelContainer

## states/state_panel.gd
## UI component for managing logic brick states (Layers)
## Provides a 30-button grid for Visibility toggling and Initial State selection.

signal visible_states_changed(mask: int)
signal initial_state_changed(state_index: int)
signal active_edit_state_changed(state_index: int)  # which state new bricks are added to

# Config
const STATE_COUNT = 30
const BASE_BUTTON_SIZE = Vector2(24, 24)  # Base size at 1x DPI
const GRID_COLUMNS = 30

# DPI Scaling
var editor_scale: float = 1.0  # Set by LogicBricksEditor
var button_size: Vector2 = BASE_BUTTON_SIZE  # Scaled dynamically

# UI Elements
var grid: HFlowContainer
var buttons: Array[Button] = []
var _style_box_active: StyleBoxFlat
var _style_box_inactive: StyleBoxFlat
var _style_box_initial: StyleBoxFlat # initial-State style; the asterisk itself is custom-drawn
var _style_box_editing: StyleBoxFlat  # Red style for active editing state

# Data
var visible_mask: int = 1 # Bitmask (Default state 1 visible)
var initial_state: int = 0 # 0-indexed (State 1)
var active_edit_state: int = 0 # 0-indexed - which state new bricks will be added to
var occupied_states: int = 0 # Bitmask of states containing logic
var state_names: Dictionary = {}

func _init():
	# No fixed minimum width — adapts to available space
	# Height is 0 so PanelContainer auto-expands to fit wrapped grid rows
	custom_minimum_size = Vector2(0, 0)

	# Remove default PanelContainer padding for tight spacing
	var panel_style = StyleBoxFlat.new()
	panel_style.bg_color = Color(0, 0, 0, 0)  # Transparent background
	panel_style.content_margin_left = 0
	panel_style.content_margin_top = 0
	panel_style.content_margin_right = 0
	panel_style.content_margin_bottom = 0
	add_theme_stylebox_override("panel", panel_style)

	# Setup Styles
	_style_box_active = StyleBoxFlat.new()
	_style_box_active.bg_color = Color(0.2, 0.6, 1.0) # Bright Blue
	_style_box_active.corner_radius_top_left = 4
	_style_box_active.corner_radius_top_right = 4
	_style_box_active.corner_radius_bottom_right = 4
	_style_box_active.corner_radius_bottom_left = 4

	_style_box_inactive = StyleBoxFlat.new()
	_style_box_inactive.bg_color = Color(0.2, 0.2, 0.2) # Dark Grey
	_style_box_inactive.corner_radius_top_left = 4
	_style_box_inactive.corner_radius_top_right = 4
	_style_box_inactive.corner_radius_bottom_right = 4
	_style_box_inactive.corner_radius_bottom_left = 4

	# Style for active editing state (red border to indicate where new bricks go)
	_style_box_editing = StyleBoxFlat.new()
	_style_box_editing.bg_color = Color(0.5, 0.1, 0.1, 0.8) # Dark red background
	_style_box_editing.corner_radius_top_left = 4
	_style_box_editing.corner_radius_top_right = 4
	_style_box_editing.corner_radius_bottom_right = 4
	_style_box_editing.corner_radius_bottom_left = 4
	_style_box_editing.border_width_left = 2
	_style_box_editing.border_width_top = 2
	_style_box_editing.border_width_right = 2
	_style_box_editing.border_width_bottom = 2
	_style_box_editing.border_color = Color(1.0, 0.2, 0.2) # High-contrast red outline

func _ready():
	# Apply DPI scaling to button sizes
	button_size = BASE_BUTTON_SIZE / editor_scale

	setup_ui()
	call_deferred("update_visuals")

	# Dynamic column count based on available width
	resized.connect(_on_panel_resized)
	call_deferred("_on_panel_resized")

## HFlowContainer auto-wraps — no manual column adjustment needed
func _on_panel_resized():
	pass

# Drag State
var _is_dragging: bool = false
var _drag_target_value: bool = true

func setup_ui():
	# Clean up children
	for child in get_children():
		child.queue_free()

	buttons.clear()

	# Flow container — auto-wraps based on available width, centered
	grid = HFlowContainer.new()
	grid.alignment = FlowContainer.ALIGNMENT_CENTER
	grid.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	grid.add_theme_constant_override("h_separation", int(2 / editor_scale))
	grid.add_theme_constant_override("v_separation", int(2 / editor_scale))
	add_child(grid)

	# Add View Mode label and button
	var view_label = Label.new()
	view_label.text = "View:"
	view_label.add_theme_font_size_override("font_size", int(10 / editor_scale))
	view_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	view_label.custom_minimum_size = Vector2(38 / editor_scale, button_size.y)
	view_label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	grid.add_child(view_label)

	# Add Side-by-Side toggle button
	var side_by_side_btn = Button.new()
	side_by_side_btn.name = "ViewModeButton"
	side_by_side_btn.custom_minimum_size = Vector2(85 / editor_scale, button_size.y)
	side_by_side_btn.text = "Normal"
	side_by_side_btn.tooltip_text = "Toggle between Normal (filtered) and Side-by-Side (grouped) layout"
	side_by_side_btn.toggle_mode = true
	side_by_side_btn.focus_mode = Control.FOCUS_NONE
	side_by_side_btn.add_theme_font_size_override("font_size", int(9 / editor_scale))

	# Update text when toggled
	side_by_side_btn.toggled.connect(func(pressed: bool):
		side_by_side_btn.text = "Side-by-Side" if pressed else "Normal"
	)

	grid.add_child(side_by_side_btn)
	# Store reference for parent to connect signal
	set_meta("view_mode_button", side_by_side_btn)

	# Create State Buttons (0-29)
	for i in range(STATE_COUNT):
		var btn = Button.new()
		btn.custom_minimum_size = button_size
		btn.text = str(i)
		btn.tooltip_text = _get_state_tooltip(i)
		btn.focus_mode = Control.FOCUS_NONE
		btn.add_theme_font_size_override("font_size", int(10 / editor_scale))

		# Connect signals
		btn.gui_input.connect(_on_button_gui_input.bind(i))
		btn.mouse_entered.connect(_on_button_mouse_entered.bind(i))

		grid.add_child(btn)
		buttons.append(btn)

func _on_button_gui_input(event: InputEvent, index: int):
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_LEFT:
			if event.pressed:
				_is_dragging = true
				var bit = (1 << index)
				_drag_target_value = not (visible_mask & bit)

				var shift = Input.is_key_pressed(KEY_SHIFT)
				var ctrl = Input.is_key_pressed(KEY_CTRL)

				if shift or ctrl:
					# Toggle individual
					if _drag_target_value:
						visible_mask |= bit
					else:
						visible_mask &= ~bit
				else:
					# Exclusive Select
					visible_mask = bit
					_drag_target_value = true # When exclusive selecting, we usually want to "turn on" during subsequent drag

				update_visuals()
				visible_states_changed.emit(visible_mask)
			else:
				_is_dragging = false
			accept_event()

		elif event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
			# Right Click: Set Active Editing State (where new bricks go)
			set_active_edit_state(index)
			accept_event()

		elif event.button_index == MOUSE_BUTTON_MIDDLE and event.pressed:
			# Middle Click: Set Initial/Default State
			set_initial_state(index)
			accept_event()

func _on_button_mouse_entered(index: int):
	if _is_dragging:
		var bit = (1 << index)
		if _drag_target_value:
			visible_mask |= bit
		else:
			visible_mask &= ~bit

		update_visuals()
		visible_states_changed.emit(visible_mask)


func set_initial_state(index: int):
	if initial_state != index:
		initial_state = index
		update_visuals()
		initial_state_changed.emit(initial_state)

## Set which state new bricks will be added to (right-click)
func set_active_edit_state(index: int):
	if active_edit_state != index:
		active_edit_state = index
		update_visuals()
		active_edit_state_changed.emit(active_edit_state)

func get_active_edit_state() -> int:
	return active_edit_state

func set_occupied_mask(mask: int):
	if occupied_states != mask:
		occupied_states = mask
		update_visuals()

func set_state_names(names: Dictionary):
	state_names = names.duplicate()
	_update_button_tooltips()

func set_state_name(index: int, state_name: String):
	if state_name.strip_edges().is_empty():
		state_names.erase(index)
	else:
		state_names[index] = state_name.strip_edges()
	_update_button_tooltip(index)

## Update the color used for the active edit state (indicator and frames)
func update_editing_color(color: Color):
	_style_box_editing.bg_color = color.darkened(0.5)
	# The border stays red so the active edit state is always marked.
	update_visuals()

func _get_state_tooltip(index: int) -> String:
	var custom_name := str(state_names.get(index, "")).strip_edges()
	return custom_name if not custom_name.is_empty() else "State %d" % index

func _update_button_tooltips():
	for i in range(buttons.size()):
		_update_button_tooltip(i)

func _update_button_tooltip(index: int):
	if index >= 0 and index < buttons.size():
		buttons[index].tooltip_text = _get_state_tooltip(index)

func update_visuals():
	for i in range(STATE_COUNT):
		var btn = buttons[i]
		var is_visible = (visible_mask & (1 << i)) != 0
		var is_initial = (initial_state == i)
		var is_editing = (active_edit_state == i)  # Active editing state (red)
		var is_occupied = (occupied_states & (1 << i)) != 0

		# Clear all previous style overrides first
		btn.remove_theme_stylebox_override("normal")
		btn.remove_theme_stylebox_override("hover")
		btn.remove_theme_stylebox_override("pressed")
		btn.remove_theme_color_override("font_color")

		# set pressed state conceptually for button style
		btn.flat = false # Ensure background renders

		# Priority: Selected (Blue) vs Active/Editing (Red Outline)
		if is_visible:
			# Visible state gets blue background
			btn.add_theme_stylebox_override("normal", _style_box_active)
			btn.add_theme_stylebox_override("hover", _style_box_active)
			btn.add_theme_stylebox_override("pressed", _style_box_active)
			btn.add_theme_color_override("font_color", Color.WHITE)

			if is_editing:
				# If also editing, override style with red border
				var dual_style = _style_box_active.duplicate()
				dual_style.border_width_left = 2
				dual_style.border_width_top = 2
				dual_style.border_width_right = 2
				dual_style.border_width_bottom = 2
				dual_style.border_color = Color(1.0, 0.2, 0.2) # Active Red Border
				btn.add_theme_stylebox_override("normal", dual_style)
				btn.add_theme_stylebox_override("hover", dual_style)
		elif is_editing:
			# Not visible but active for editing (Rare, but possible)
			btn.add_theme_stylebox_override("normal", _style_box_editing)
			btn.add_theme_stylebox_override("hover", _style_box_editing)
			btn.add_theme_stylebox_override("pressed", _style_box_editing)
			btn.add_theme_color_override("font_color", Color.WHITE)
		else:
			# Inactive
			btn.add_theme_stylebox_override("normal", _style_box_inactive)
			btn.add_theme_stylebox_override("hover", _style_box_inactive)
			btn.add_theme_stylebox_override("pressed", _style_box_inactive)
			btn.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))

		# State indicators (asterisk and dot) are drawn by a draw hook on each button.

		if not btn.has_meta("custom_draw_setup"):
			btn.draw.connect(_on_button_draw.bind(btn, i))
			btn.set_meta("custom_draw_setup", true)

		btn.queue_redraw()

func _on_button_draw(btn: Button, index: int):
	var size = btn.get_size()
	var is_initial = (initial_state == index)
	var is_occupied = (occupied_states & (1 << index)) != 0

	# Draw Initial State Asterisk (Top Right)
	if is_initial:
		var font = btn.get_theme_font("font")
		var pos = Vector2(size.x - 8, 8)
		btn.draw_string(font, pos, "*", HORIZONTAL_ALIGNMENT_CENTER, -1, 10, Color.WHITE)

	# Draw Occupied Dot (Bottom Center)
	if is_occupied:
		var dot_pos = Vector2(size.x / 2, size.y - 4)
		btn.draw_circle(dot_pos, 1.5, Color.WHITE)

func get_visible_mask() -> int:
	return visible_mask

