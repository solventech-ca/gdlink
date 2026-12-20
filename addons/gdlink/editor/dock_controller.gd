@tool
extends RefCounted

## Where the GDLink panel lives (bottom panel, a side dock slot, or a floating window).
## Owns the dock position, the dock chooser popup, the floating window and its backdrop,
## and the saved preference. It moves the panel it is given (setup); plugin.gd restores and tears down through it.
## It never touches the graph.

enum DockPosition { BOTTOM_PANEL, LEFT_TOP, LEFT_BOTTOM, RIGHT_TOP, RIGHT_BOTTOM, FLOATING }

var panel: Control = null
var current_dock_position: int = DockPosition.BOTTOM_PANEL
var floating_window: Window = null  # Floating window for pop-out panel
var dock_popup: PopupPanel = null
var _plugin_p: Callable
var _selected_object_p: Callable

func setup(p_panel: Control, plugin_provider: Callable, selected_object_provider: Callable) -> void:
	panel = p_panel
	_plugin_p = plugin_provider
	_selected_object_p = selected_object_provider

func _plugin():
	return _plugin_p.call()

func _selected_object():
	return _selected_object_p.call()


## Show dock position popup menu
func _on_popout_pressed():
	if dock_popup and dock_popup.visible:
		dock_popup.hide()
		return
	_show_dock_popup()

## Create and show the dock position popup
func _show_dock_popup():
	if not _plugin():
		push_error("GDLink: Cannot show dock popup - no _plugin() reference")
		return

	# Clean up old popup
	if dock_popup and is_instance_valid(dock_popup):
		dock_popup.queue_free()

	dock_popup = PopupPanel.new()
	dock_popup.size = Vector2i(200, 220)

	var vbox = VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 4)
	vbox.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	vbox.offset_left = 8
	vbox.offset_top = 8
	vbox.offset_right = -8
	vbox.offset_bottom = -8

	# Title
	var title_hbox = HBoxContainer.new()
	title_hbox.alignment = BoxContainer.ALIGNMENT_CENTER
	var title = Label.new()
	title.text = "Dock Position"
	title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	title.add_theme_font_size_override("font_size", 14)
	title_hbox.add_child(title)
	vbox.add_child(title_hbox)

	# Visual dock slot grid (Left / Center / Right)
	var grid_container = HBoxContainer.new()
	grid_container.add_theme_constant_override("separation", 2)
	grid_container.custom_minimum_size.y = 40

	# Left dock button
	var ul_btn = _create_dock_slot_button("Left", DockPosition.LEFT_TOP)
	grid_container.add_child(ul_btn)

	# Center spacer (represents the main editor area)
	var center = Panel.new()
	center.custom_minimum_size = Vector2(80, 0)
	center.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var center_style = StyleBoxFlat.new()
	center_style.bg_color = Color(0.2, 0.2, 0.2, 0.5)
	center_style.corner_radius_top_left = 2
	center_style.corner_radius_top_right = 2
	center_style.corner_radius_bottom_left = 2
	center_style.corner_radius_bottom_right = 2
	center.add_theme_stylebox_override("panel", center_style)
	grid_container.add_child(center)

	# Right dock button
	var ur_btn = _create_dock_slot_button("Right", DockPosition.RIGHT_TOP)
	grid_container.add_child(ur_btn)

	vbox.add_child(grid_container)

	vbox.add_child(HSeparator.new())

	# Bottom Panel button
	var bottom_btn = Button.new()
	bottom_btn.text = "Bottom Panel" + ("  *" if current_dock_position == DockPosition.BOTTOM_PANEL else "")
	bottom_btn.alignment = HORIZONTAL_ALIGNMENT_CENTER
	bottom_btn.pressed.connect(_dock_to_position.bind(DockPosition.BOTTOM_PANEL))
	vbox.add_child(bottom_btn)

	# Make Floating button
	var float_btn = Button.new()
	float_btn.text = "Make Floating" + ("  *" if current_dock_position == DockPosition.FLOATING else "")
	float_btn.alignment = HORIZONTAL_ALIGNMENT_CENTER
	float_btn.pressed.connect(_dock_to_position.bind(DockPosition.FLOATING))
	vbox.add_child(float_btn)

	vbox.add_child(HSeparator.new())

	# Close button
	var close_btn = Button.new()
	close_btn.text = "x Close"
	close_btn.alignment = HORIZONTAL_ALIGNMENT_CENTER
	close_btn.pressed.connect(_close_dock_popup)
	vbox.add_child(close_btn)

	dock_popup.add_child(vbox)

	# Position popup below the PopOut button using screen coordinates
	var main_toolbar = panel.get_node_or_null("MainVBox/MainToolbar")
	var btn = main_toolbar.get_node_or_null("PopOutButton") if main_toolbar else null

	# Add to editor tree so it renders above everything
	_plugin().get_editor_interface().get_base_control().add_child(dock_popup)

	if btn:
		var btn_screen_pos = btn.get_screen_position()
		var btn_size = btn.size
		dock_popup.position = Vector2i(int(btn_screen_pos.x), int(btn_screen_pos.y + btn_size.y + 4))

	dock_popup.popup()

## Create a visual dock slot button for the popup
func _create_dock_slot_button(label: String, dock_pos: int) -> Button:
	var btn = Button.new()
	btn.text = label
	btn.custom_minimum_size = Vector2(44, 36)
	btn.size_flags_vertical = Control.SIZE_EXPAND_FILL
	if current_dock_position == dock_pos:
		var active_style = StyleBoxFlat.new()
		active_style.bg_color = Color(0.3, 0.5, 0.8, 0.8)
		active_style.corner_radius_top_left = 3
		active_style.corner_radius_top_right = 3
		active_style.corner_radius_bottom_left = 3
		active_style.corner_radius_bottom_right = 3
		btn.add_theme_stylebox_override("normal", active_style)
	btn.pressed.connect(_dock_to_position.bind(dock_pos))
	return btn

## Close the dock popup
func _close_dock_popup():
	if dock_popup and is_instance_valid(dock_popup):
		dock_popup.hide()

## Reset anchors and offsets for panel fill
func _reset_anchors():
	panel.anchor_left = 0
	panel.anchor_top = 0
	panel.anchor_right = 1
	panel.anchor_bottom = 1
	panel.offset_left = 0
	panel.offset_top = 0
	panel.offset_right = 0
	panel.offset_bottom = 0

## Remove panel from its current dock location
func _remove_from_current_dock():
	if not _plugin():
		return
	match current_dock_position:
		DockPosition.BOTTOM_PANEL:
			_plugin().remove_control_from_bottom_panel(panel)
		DockPosition.FLOATING:
			if floating_window and is_instance_valid(floating_window):
				floating_window.remove_child(panel)
				floating_window.queue_free()
				floating_window = null
		DockPosition.LEFT_TOP, DockPosition.RIGHT_TOP:
			_plugin().remove_control_from_docks(panel)
	# Safety: ensure we are fully detached from any parent
	var current_parent = panel.get_parent()
	if current_parent:
		current_parent.remove_child(panel)
	_reset_anchors()

## Move panel to the specified dock position
func _dock_to_position(pos: int):
	_close_dock_popup()

	if not _plugin():
		push_error("GDLink: Cannot dock - no _plugin() reference")
		return

	if pos == current_dock_position:
		# Already there - for floating, bring to front
		if pos == DockPosition.FLOATING and floating_window:
			floating_window.grab_focus()
		return

	_remove_from_current_dock()

	match pos:
		DockPosition.BOTTOM_PANEL:
			panel.name = "LogicBricksPanel"  # Bottom panel uses title param, but keep original name
			_plugin().bottom_panel_button = _plugin().add_control_to_bottom_panel(panel, "GDLink")
			_plugin().make_bottom_panel_item_visible(panel)
			current_dock_position = DockPosition.BOTTOM_PANEL
		DockPosition.LEFT_TOP:
			panel.name = "GDLink"  # Side dock tab uses control name
			_plugin().add_control_to_dock(EditorPlugin.DOCK_SLOT_LEFT_UL, panel)
			current_dock_position = DockPosition.LEFT_TOP
		DockPosition.RIGHT_TOP:
			panel.name = "GDLink"  # Side dock tab uses control name
			_plugin().add_control_to_dock(EditorPlugin.DOCK_SLOT_RIGHT_UL, panel)
			current_dock_position = DockPosition.RIGHT_TOP
		DockPosition.FLOATING:
			_create_floating_window()
			current_dock_position = DockPosition.FLOATING
	# Persist dock position preference across editor restarts
	_save_dock_preference()

## Save current dock position to EditorSettings for persistence
func _save_dock_preference():
	if not _plugin():
		return
	var settings = _plugin().get_editor_interface().get_editor_settings()
	if settings:
		settings.set_setting("gdlink/dock_position", current_dock_position)

## Read saved dock position from EditorSettings (called by plugin.gd)
func get_saved_dock_position() -> int:
	if _plugin():
		var settings = _plugin().get_editor_interface().get_editor_settings()
		if settings and settings.has_setting("gdlink/dock_position"):
			return settings.get_setting("gdlink/dock_position")
	return DockPosition.BOTTOM_PANEL  # Default

## Create a floating window and move the panel into it
func _create_floating_window():
	floating_window = Window.new()
	floating_window.title = "GDLink"
	if _selected_object():
		floating_window.title += " - " + _selected_object().name

	floating_window.size = Vector2i(1200, 600)
	floating_window.min_size = Vector2i(800, 400)
	floating_window.initial_position = Window.WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_MOUSE_FOCUS

	# A Window clears to the project's own clear colour (rendering/environment/defaults/default_clear_color) and the
	# toolbar and graph containers are transparent, so a light-cleared game showed through the popped-out panel.
	# Put an opaque editor-themed backdrop behind it; the game's clear colour itself is left alone.
	floating_window.add_child(_create_floating_backdrop())
	floating_window.add_child(panel)
	_reset_anchors()

	_plugin().get_editor_interface().get_base_control().add_child(floating_window)
	floating_window.close_requested.connect(_on_window_close_requested)
	floating_window.show()

## Opaque full-window panel in the editor's own background style (follows light/dark editor themes).
func _create_floating_backdrop() -> Panel:
	var backdrop := Panel.new()
	backdrop.name = "GDLinkFloatingBackdrop"
	backdrop.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	backdrop.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var base: Control = _plugin().get_editor_interface().get_base_control()
	var style: StyleBox = null
	if base and base.has_theme_stylebox("Background", "EditorStyles"):
		style = base.get_theme_stylebox("Background", "EditorStyles")
	# Only trust a fully opaque flat box; anything else falls back to the editor's base colour.
	if not (style is StyleBoxFlat and (style as StyleBoxFlat).bg_color.a >= 1.0):
		var flat := StyleBoxFlat.new()
		var settings: EditorSettings = _plugin().get_editor_interface().get_editor_settings()
		var base_color := Color(0.13, 0.14, 0.17)
		if settings and settings.has_setting("interface/theme/base_color"):
			base_color = settings.get_setting("interface/theme/base_color")
		base_color.a = 1.0
		flat.bg_color = base_color
		style = flat
	backdrop.add_theme_stylebox_override("panel", style)
	return backdrop

## Handle floating window close - return panel to bottom panel
func _on_window_close_requested():
	_dock_to_position(DockPosition.BOTTOM_PANEL)
