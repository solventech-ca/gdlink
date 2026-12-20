@tool
extends RefCounted

## The editor toolbars.
## Builds and wires the main toolbar (pop-out, FPS / VSync, Clear, Rename, Vars, Controls, Debug, Presets, Tutorials)
## and the per-column add-brick toolbar over the graph, keeps both responsive to width, and owns the Controls popup.
## Every action is an editor command passed to setup(); the toolbar never edits the graph.

var toolbar: HBoxContainer = null
var controls_popup: PopupPanel = null
var _graph_edit_p: Callable
var _plugin_p: Callable
var _cmd: Dictionary = {}

func setup(providers: Dictionary, commands: Dictionary) -> void:
	_graph_edit_p = providers.graph_edit
	_plugin_p = providers.plugin
	_cmd = commands

func _graph_edit() -> GraphEdit:
	return _graph_edit_p.call()

func _plugin():
	return _plugin_p.call()

## The main toolbar: the UIComponents bar, then Rename and Vars.
func build_main_toolbar(main_vbox: Control, ui_components) -> HBoxContainer:
	toolbar = ui_components.create_main_toolbar()
	toolbar.name = "MainToolbar"
	main_vbox.add_child(toolbar)

	# Connect toolbar signals
	toolbar.get_node("FPSToggleButton").toggled.connect(_cmd.fps_toggled)
	toolbar.get_node("VSyncToggleButton").toggled.connect(_on_vsync_toggled)

	# Sync toggle states with current project settings
	var saved_fps_pref = ProjectSettings.get_setting("gdlink/debug/show_fps", false)
	var fps_button: Button = toolbar.get_node_or_null("FPSToggleButton")
	if fps_button:
		fps_button.button_pressed = saved_fps_pref

	var saved_vsync_mode = int(ProjectSettings.get_setting("display/window/vsync/vsync_mode", DisplayServer.VSYNC_ENABLED))
	var vsync_button: Button = toolbar.get_node_or_null("VSyncToggleButton")
	if vsync_button:
		vsync_button.button_pressed = saved_vsync_mode != DisplayServer.VSYNC_DISABLED
	toolbar.get_node("PopOutButton").pressed.connect(_cmd.popout)
	toolbar.get_node("ClearButton").pressed.connect(_cmd.clear)


	# Add Rename Runtime button to toolbar
	var rename_btn = Button.new()
	rename_btn.name = "RenameRuntimeButton"
	rename_btn.text = "Rename"
	rename_btn.tooltip_text = "Rename the GDLink runtime node"
	rename_btn.pressed.connect(_cmd.rename_runtime)
	toolbar.add_child(rename_btn)

	# Add Vars button to toolbar (toggles local variables panel)
	var vars_btn = Button.new()
	vars_btn.name = "VarsButton"
	vars_btn.text = "Vars"
	vars_btn.tooltip_text = "Toggle local variables panel"
	vars_btn.focus_mode = Control.FOCUS_NONE
	vars_btn.pressed.connect(_cmd.vars)
	toolbar.add_child(vars_btn)

	# Connect toolbar resize for responsive layout
	toolbar.resized.connect(_on_toolbar_resized)
	call_deferred("_on_toolbar_resized")
	return toolbar

func _insert_left(button: Control) -> void:
	var spacer_left = toolbar.get_node_or_null("spacer_left")
	if spacer_left:
		toolbar.add_child(button)
		toolbar.move_child(button, spacer_left.get_index())
	else:
		toolbar.add_child(button)

## The left group, each inserted before spacer_left: Controls, the Debug menu, the Presets menu, Tutorials.
func add_left_group(debug_button: Control, presets_button: Control, tutorials_url: String) -> void:
	# CONTROLS button in toolbar — opens popup with shortcuts and settings
	var controls_btn = Button.new()
	controls_btn.name = "ControlsButton"
	controls_btn.text = "Controls"
	controls_btn.tooltip_text = "Keyboard shortcuts and display settings"
	controls_btn.focus_mode = Control.FOCUS_NONE
	_insert_left(controls_btn)
	controls_btn.pressed.connect(_on_controls_pressed)
	_insert_left(debug_button)
	_insert_left(presets_button)
	# TUTORIALS: opens the step-by-step GDLink tutorials in the browser
	var tutorials_btn = Button.new()
	tutorials_btn.name = "TutorialsButton"
	tutorials_btn.text = "Tutorials"
	tutorials_btn.tooltip_text = ("Step-by-step GDLink tutorials (opens your browser). The user guide is under Project > "
			+ "Tools > GDLink User Guide.")
	tutorials_btn.focus_mode = Control.FOCUS_NONE
	_insert_left(tutorials_btn)
	tutorials_btn.pressed.connect(func() -> void: OS.shell_open(tutorials_url))

## Adapt toolbar content based on available width
func _on_toolbar_resized():
	var toolbar = toolbar
	if not toolbar:
		return
	var w = toolbar.size.x
	if w <= 0:
		return

	# Width thresholds
	var very_narrow = w < 300  # Side docks (~280px)
	var narrow = w < 450       # Medium-narrow

	# Spacer and selection label — hide when narrow
	var spacer_l = toolbar.get_node_or_null("spacer_left")
	var spacer_r = toolbar.get_node_or_null("spacer_right")
	var sel_label = toolbar.get_node_or_null("SelectedNodeLabel")
	if spacer_l:
		spacer_l.visible = not narrow
	if spacer_r:
		spacer_r.visible = not narrow
	if sel_label:
		sel_label.visible = not narrow

	# In very narrow mode, abbreviate button text and hide separators
	var fps_btn = toolbar.get_node_or_null("FPSToggleButton")
	var vsync_btn = toolbar.get_node_or_null("VSyncToggleButton")
	var clear_btn = toolbar.get_node_or_null("ClearButton")
	var ctrl_btn = toolbar.get_node_or_null("ControlsButton")
	var debug_btn = toolbar.get_node_or_null("DebugButton")
	var rename_btn = toolbar.get_node_or_null("RenameRuntimeButton")
	var vars_btn = toolbar.get_node_or_null("VarsButton")

	if fps_btn:
		fps_btn.text = "F" if very_narrow else "FPS"
		fps_btn.tooltip_text = "FPS counter" if very_narrow else "Toggle FPS counter in running game"
	if vsync_btn:
		vsync_btn.text = "VS" if very_narrow else "VSync"
		vsync_btn.tooltip_text = "VSync toggle" if very_narrow else "Toggle project VSync (display/window setting)"
	if clear_btn:
		clear_btn.text = "X" if very_narrow else "Clear"
		clear_btn.tooltip_text = "Clear all bricks"
	if ctrl_btn:
		ctrl_btn.text = "?" if very_narrow else "Controls"
	if debug_btn:
		debug_btn.visible = not very_narrow
	var preset_btn = toolbar.get_node_or_null("PresetsButton")
	if preset_btn:
		preset_btn.text = "P" if very_narrow else "Presets"
	if rename_btn:
		rename_btn.visible = not very_narrow
	if vars_btn:
		vars_btn.text = "V" if very_narrow else "Vars"

	# Hide separators in very narrow mode
	for child in toolbar.get_children():
		if child is VSeparator:
			child.visible = not very_narrow

	# Also adapt AddBrickToolbar button text
	var overlay = _graph_edit().get_parent() if _graph_edit() else null
	if overlay:
		var add_toolbar = overlay.get_node_or_null("AddBrickToolbar")
		if add_toolbar:
			var atw = add_toolbar.size.x
			if atw <= 0:
				return
			var a_very_narrow = atw < 300
			var a_narrow = atw < 450
			var btn_l = add_toolbar.get_node_or_null("AddListenerButton_Column")
			var btn_g = add_toolbar.get_node_or_null("AddGateButton_Column")
			var btn_e = add_toolbar.get_node_or_null("AddExecutorButton_Column")
			if btn_l:
				btn_l.text = "+L" if a_very_narrow else ("+ L" if a_narrow else "+ Listeners")
			if btn_g:
				btn_g.text = "+G" if a_very_narrow else ("+ G" if a_narrow else "+ Gates")
			if btn_e:
				btn_e.text = "+E" if a_very_narrow else ("+ E" if a_narrow else "+ Executors")
			# Hide spacers in very narrow to let buttons pack tightly
			var sl = add_toolbar.get_node_or_null("add_brick_spacer_left")
			var sr = add_toolbar.get_node_or_null("add_brick_spacer_right")
			if sl:
				sl.visible = not a_very_narrow
			if sr:
				sr.visible = not a_very_narrow

## Show controls popup with keyboard shortcuts and display settings
func _on_controls_pressed():
	if controls_popup and is_instance_valid(controls_popup) and controls_popup.visible:
		controls_popup.hide()
		return

	if controls_popup and is_instance_valid(controls_popup):
		controls_popup.queue_free()

	controls_popup = PopupPanel.new()
	controls_popup.size = Vector2i(310, 620)

	var vbox = VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 4)
	vbox.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	vbox.offset_left = 8
	vbox.offset_top = 8
	vbox.offset_right = -8
	vbox.offset_bottom = -8

	# Keyboard shortcuts
	var shortcuts_label = Label.new()
	shortcuts_label.text = ("Middle Mouse: Pan canvas\nScroll Wheel: Zoom in/out\nLeft Click: Select brick\nDrag from "
			+ "port: Create connection\nRight Click connection: Delete connection\nRight Click brick: Copy, Color, Delete "
			+ "(rename listeners/executors in their Name field)\nRight Click state frame: Rename, Color\nRight Click canvas "
			+ "with bricks selected: Assign/Add/Remove Selected to the active edit state\nClick -/+: Minimize/expand brick\n"
			+ "x: Delete selected brick\nCtrl+C: Copy selected bricks\nCtrl+V: Paste bricks\nCtrl+Z: Undo\nCtrl+Shift+Z / "
			+ "Ctrl+Y: Redo\nH: Hide selected bricks\nAlt+H: Unhide all bricks\nCtrl+H: Hide unselected bricks\nShift+A: Add "
			+ "brick menu\nV: Toggle Variables panel\n\nState Panel:\nLeft Click: View state (exclusive)\nShift/Ctrl+Click: "
			+ "Toggle state visibility\nRight Click: Set active editing state\nMiddle Click: Set initial/default state")
	shortcuts_label.add_theme_font_size_override("font_size", 12)
	shortcuts_label.modulate = Color(1, 1, 1, 0.85)
	vbox.add_child(shortcuts_label)

	# Hidden bricks counter
	var hidden_count = _cmd.hidden_brick_count.call()
	if hidden_count > 0:
		var hidden_label = Label.new()
		hidden_label.text = "%d brick(s) hidden (Alt+H to unhide)" % hidden_count
		hidden_label.add_theme_font_size_override("font_size", 11)
		hidden_label.add_theme_color_override("font_color", Color(1.0, 0.6, 0.3))
		vbox.add_child(hidden_label)

	vbox.add_child(HSeparator.new())

	# Settings header
	var header = Label.new()
	header.text = "Settings:"
	header.add_theme_font_size_override("font_size", 11)
	header.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	vbox.add_child(header)

	# Zoom controls
	var zoom_hbox = HBoxContainer.new()
	zoom_hbox.add_theme_constant_override("separation", 4)
	var zoom_out = Button.new()
	zoom_out.text = "-"
	zoom_out.custom_minimum_size = Vector2(28, 24)
	zoom_out.pressed.connect(func(): _graph_edit().zoom = max(0.1, _graph_edit().zoom - 0.1))
	zoom_hbox.add_child(zoom_out)
	var zoom_reset = Button.new()
	zoom_reset.text = "100%"
	zoom_reset.custom_minimum_size = Vector2(48, 24)
	zoom_reset.pressed.connect(func(): _graph_edit().zoom = 1.0)
	zoom_hbox.add_child(zoom_reset)
	var zoom_in = Button.new()
	zoom_in.text = "+"
	zoom_in.custom_minimum_size = Vector2(28, 24)
	zoom_in.pressed.connect(func(): _graph_edit().zoom = min(2.0, _graph_edit().zoom + 0.1))
	zoom_hbox.add_child(zoom_in)
	var zoom_lbl = Label.new()
	zoom_lbl.text = " Zoom"
	zoom_lbl.add_theme_font_size_override("font_size", 11)
	zoom_hbox.add_child(zoom_lbl)
	vbox.add_child(zoom_hbox)

	# Minimap toggle
	var minimap = CheckButton.new()
	minimap.text = "Show Minimap"
	minimap.button_pressed = _graph_edit().minimap_enabled
	minimap.add_theme_font_size_override("font_size", 11)
	minimap.toggled.connect(func(p): _graph_edit().minimap_enabled = p)
	vbox.add_child(minimap)

	# Show Grid toggle
	var grid_btn = CheckButton.new()
	grid_btn.text = "Show Grid"
	grid_btn.button_pressed = _graph_edit().show_grid
	grid_btn.add_theme_font_size_override("font_size", 11)
	grid_btn.toggled.connect(func(p): _graph_edit().show_grid = p)
	vbox.add_child(grid_btn)

	controls_popup.add_child(vbox)

	# Position below button
	var main_toolbar = toolbar
	if not main_toolbar:
		main_toolbar = toolbar
	var ctrl_btn = main_toolbar.get_node_or_null("ControlsButton") if main_toolbar else null
	if _plugin():
		_plugin().get_editor_interface().get_base_control().add_child(controls_popup)
	if ctrl_btn:
		var pos = ctrl_btn.get_screen_position()
		controls_popup.position = Vector2i(int(pos.x), int(pos.y + ctrl_btn.size.y + 4))
	controls_popup.popup()

## Toggle project vsync (persists to Project Settings and applies immediately to the editor window).
func _on_vsync_toggled(enabled: bool):
	var mode = DisplayServer.VSYNC_ENABLED if enabled else DisplayServer.VSYNC_DISABLED
	ProjectSettings.set_setting("display/window/vsync/vsync_mode", mode)
	ProjectSettings.save()
	# Godot applies the new vsync mode the next time the project runner opens, so testers only need to toggle once.

func _create_column_add_button(category: String, _color: Color = Color.WHITE):
	# Find or create the toolbar (one-time setup)
	# Search the overlay container (the parent of _graph_edit()).
	var overlay = _graph_edit().get_parent()
	var toolbar = overlay.get_node_or_null("AddBrickToolbar")
	if not toolbar:
		toolbar = HBoxContainer.new()
		toolbar.name = "AddBrickToolbar"
		toolbar.custom_minimum_size = Vector2(0, 30)

		# Top-wide anchoring so it fills available width
		toolbar.set_anchors_preset(Control.PRESET_TOP_WIDE)
		toolbar.offset_top = 5
		toolbar.offset_bottom = 35
		toolbar.add_theme_constant_override("separation", 4)
		toolbar.clip_contents = true
		toolbar.mouse_filter = Control.MOUSE_FILTER_IGNORE

		# Connect resize to adapt button text for narrow widths
		toolbar.resized.connect(_on_toolbar_resized)

		var overlay_parent = _graph_edit().get_parent()
		overlay_parent.add_child(toolbar)

		# Left spacer (pushes category buttons to center)
		var spacer_l = Control.new()
		spacer_l.name = "add_brick_spacer_left"
		spacer_l.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		toolbar.add_child(spacer_l)

		# Category buttons will be added between spacers by the caller
		# After all 3 categories: right group (↕ ↻) + right spacer added below

	# Check if button already exists (avoid duplicates)
	if toolbar.has_node("Add%sButton_Column" % category):
		return

	# Category names as shown on the buttons
	var display_names = {
		"Listener": "Listeners",
		"Gate": "Gates",
		"Executor": "Executors"
	}
	var display_name = display_names.get(category, category)

	var btn = Button.new()
	btn.name = "Add%sButton_Column" % category
	btn.text = "+ %s" % display_name
	btn.tooltip_text = "Add %s (%s) Brick" % [display_name, category]
	btn.custom_minimum_size = Vector2(40, 26)
	btn.focus_mode = Control.FOCUS_NONE
	btn.add_theme_color_override("font_color", Color.WHITE)
	btn.pressed.connect(func(): _cmd.add_brick_menu.call(category, btn))

	# Insert before right spacer to keep +L/+G/+E centered
	var right_spacer = toolbar.get_node_or_null("add_brick_spacer_right")
	if right_spacer:
		toolbar.add_child(btn)
		toolbar.move_child(btn, right_spacer.get_index())
	else:
		toolbar.add_child(btn)

	# After all 3 category buttons exist, add utility buttons + right spacer
	if not toolbar.has_node("add_brick_spacer_right"):
		if (toolbar.has_node("AddListenerButton_Column") and toolbar.has_node("AddGateButton_Column")
				and toolbar.has_node("AddExecutorButton_Column")):
			# Expand/Collapse button (right beside +Executors)
			var toggle_btn = Button.new()
			toggle_btn.name = "ToggleExpandButton"
			toggle_btn.text = "↕"
			toggle_btn.tooltip_text = "Toggle all bricks expanded/collapsed"
			toggle_btn.focus_mode = Control.FOCUS_NONE
			toggle_btn.custom_minimum_size = Vector2(32, 26)
			toggle_btn.toggle_mode = true
			toggle_btn.button_pressed = true
			var style_toggle = StyleBoxFlat.new()
			style_toggle.bg_color = Color(0.2, 0.2, 0.2, 0.8)
			style_toggle.corner_radius_top_left = 4
			style_toggle.corner_radius_top_right = 4
			style_toggle.corner_radius_bottom_left = 4
			style_toggle.corner_radius_bottom_right = 4
			toggle_btn.add_theme_stylebox_override("normal", style_toggle)
			toggle_btn.add_theme_stylebox_override("pressed", style_toggle)
			toggle_btn.add_theme_stylebox_override("hover", style_toggle)
			toggle_btn.toggled.connect(_cmd.toggle_expand_all)
			toolbar.add_child(toggle_btn)

			# Refresh button
			var refresh_btn = Button.new()
			refresh_btn.name = "RefreshButton"
			refresh_btn.text = "↻"
			refresh_btn.tooltip_text = "Refresh layout, alignment, and state headers"
			refresh_btn.custom_minimum_size = Vector2(32, 26)
			refresh_btn.focus_mode = Control.FOCUS_NONE
			var style_refresh = StyleBoxFlat.new()
			style_refresh.bg_color = Color(0.2, 0.2, 0.2, 0.8)
			style_refresh.corner_radius_top_left = 4
			style_refresh.corner_radius_top_right = 4
			style_refresh.corner_radius_bottom_left = 4
			style_refresh.corner_radius_bottom_right = 4
			refresh_btn.add_theme_stylebox_override("normal", style_refresh)
			refresh_btn.add_theme_stylebox_override("hover", style_refresh)
			refresh_btn.add_theme_color_override("font_color", Color(0.4, 0.7, 1.0))
			refresh_btn.pressed.connect(_cmd.refresh)
			toolbar.add_child(refresh_btn)

			# Right spacer
			var spacer_r = Control.new()
			spacer_r.name = "add_brick_spacer_right"
			spacer_r.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			toolbar.add_child(spacer_r)
