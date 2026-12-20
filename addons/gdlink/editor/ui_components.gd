@tool
extends RefCounted

## UIComponents - UI creation and styling helpers

const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")


## Shows a short message as an editor toast (bottom right). Does nothing outside the editor.
static func notice(text: String) -> void:
	if not Engine.is_editor_hint() or not Engine.has_singleton(&"EditorInterface"):
		return
	var toaster = Engine.get_singleton(&"EditorInterface").get_editor_toaster()
	if toaster:
		toaster.push_toast(text)

const COLOR_BACKGROUND = Color("#2B2B2B")
const COLOR_PANEL = Color("#3C3C3C")
const COLOR_SENSOR = Color("#4CAF50")
const COLOR_CONTROLLER = Color("#FFC107")
const COLOR_EXECUTOR = Color("#F44336")

# Pastel Colors for Customization
const COLOR_PASTEL_RED = Color("#E57373")   # Soft Red
const COLOR_PASTEL_GREEN = Color("#81C784") # Soft Green
const COLOR_PASTEL_BLUE = Color("#64B5F6")  # Soft Blue
const COLOR_PASTEL_YELLOW = Color("#FFF176") # Soft Yellow


## Create the main toolbar and its buttons
func create_main_toolbar() -> HBoxContainer:
	var toolbar = HBoxContainer.new()
	toolbar.custom_minimum_size.y = 36
	toolbar.add_theme_constant_override("separation", 4)
	toolbar.clip_contents = true

	# Add some left padding
	var left_pad = Control.new()
	left_pad.custom_minimum_size.x = 4
	toolbar.add_child(left_pad)

	# One color for all toolbar buttons
	const BUTTON_COLOR = Color(0.4, 0.5, 0.6)  # Muted blue-gray for all buttons

	# Pop Out button (far left, icon only)
	var popout = _create_toolbar_button("⇱", BUTTON_COLOR, "Dock position")
	popout.name = "PopOutButton"
	toolbar.add_child(popout)

	# Small separator
	var sep_popout = VSeparator.new()
	sep_popout.custom_minimum_size.x = 4
	toolbar.add_child(sep_popout)

	# Adding bricks is done with the per-column "+" buttons above the graph.

	# FPS counter toggle - shows framerate in running game
	var fps_toggle = _create_toolbar_button("FPS", BUTTON_COLOR, "Toggle FPS counter in running game")
	fps_toggle.name = "FPSToggleButton"
	fps_toggle.toggle_mode = true
	# Distinct ON state: green background so toggle state is obvious
	var fps_on_style = StyleBoxFlat.new()
	fps_on_style.bg_color = Color(0.15, 0.45, 0.15, 1.0)  # Dark green
	fps_on_style.corner_radius_top_left = 2
	fps_on_style.corner_radius_top_right = 2
	fps_on_style.corner_radius_bottom_left = 2
	fps_on_style.corner_radius_bottom_right = 2
	fps_on_style.border_width_left = 1
	fps_on_style.border_width_top = 1
	fps_on_style.border_width_right = 1
	fps_on_style.border_width_bottom = 1
	fps_on_style.border_color = Color(0.3, 0.8, 0.3, 1.0)  # Bright green border
	fps_on_style.content_margin_left = 10
	fps_on_style.content_margin_top = 5
	fps_on_style.content_margin_right = 10
	fps_on_style.content_margin_bottom = 5
	fps_toggle.add_theme_stylebox_override("pressed", fps_on_style)
	var fps_on_hover = fps_on_style.duplicate()
	fps_on_hover.bg_color = Color(0.2, 0.5, 0.2, 1.0)
	fps_toggle.add_theme_stylebox_override("hover_pressed", fps_on_hover)
	toolbar.add_child(fps_toggle)

	# VSync toggle - flips the project vsync flag without diving into Project Settings
	var vsync_toggle = _create_toolbar_button("VSync", BUTTON_COLOR, "Toggle VSync (locks FPS to display refresh)")
	vsync_toggle.name = "VSyncToggleButton"
	vsync_toggle.toggle_mode = true
	var vsync_on_style = StyleBoxFlat.new()
	vsync_on_style.bg_color = Color(0.1, 0.3, 0.55, 1.0)
	vsync_on_style.corner_radius_top_left = 2
	vsync_on_style.corner_radius_top_right = 2
	vsync_on_style.corner_radius_bottom_left = 2
	vsync_on_style.corner_radius_bottom_right = 2
	vsync_on_style.border_width_left = 1
	vsync_on_style.border_width_top = 1
	vsync_on_style.border_width_right = 1
	vsync_on_style.border_width_bottom = 1
	vsync_on_style.border_color = Color(0.25, 0.55, 0.85, 1.0)
	vsync_on_style.content_margin_left = 10
	vsync_on_style.content_margin_top = 5
	vsync_on_style.content_margin_right = 10
	vsync_on_style.content_margin_bottom = 5
	vsync_toggle.add_theme_stylebox_override("pressed", vsync_on_style)
	var vsync_on_hover = vsync_on_style.duplicate()
	vsync_on_hover.bg_color = Color(0.15, 0.35, 0.6, 1.0)
	vsync_toggle.add_theme_stylebox_override("hover_pressed", vsync_on_hover)
	toolbar.add_child(vsync_toggle)

	# Separator
	var sep2 = VSeparator.new()
	sep2.custom_minimum_size.x = 4
	toolbar.add_child(sep2)

	# Clear button - using same color as others for consistency
	var clear = _create_toolbar_button("Clear", BUTTON_COLOR, "Clear all bricks")
	clear.name = "ClearButton"
	toolbar.add_child(clear)

	# Selected info label (centered between button groups)
	var spacer_left = Control.new()
	spacer_left.name = "spacer_left"
	spacer_left.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	spacer_left.size_flags_stretch_ratio = 1.0
	toolbar.add_child(spacer_left)

	var selected_label = Label.new()
	selected_label.name = "SelectedNodeLabel"
	selected_label.text = "No Selection"
	selected_label.clip_text = true
	selected_label.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	selected_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	selected_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	selected_label.size_flags_stretch_ratio = 4.0
	selected_label.add_theme_color_override("font_color", Color(0.8, 0.8, 0.8))
	toolbar.add_child(selected_label)

	# Right spacer balances left spacer - keeps label centered between button groups
	var spacer_right = Control.new()
	spacer_right.name = "spacer_right"
	spacer_right.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	spacer_right.size_flags_stretch_ratio = 1.0
	toolbar.add_child(spacer_right)

	return toolbar

## A dark toolbar button with a hint of color on the border
func _create_toolbar_button(text: String, color: Color, tooltip: String) -> Button:
	var btn = Button.new()
	btn.text = text
	btn.tooltip_text = tooltip

	# Subtle styling - dark gray with subtle color hints on border
	var style_normal = StyleBoxFlat.new()
	style_normal.bg_color = Color(0.25, 0.25, 0.25, 1.0)  # Dark gray
	style_normal.corner_radius_top_left = 2
	style_normal.corner_radius_top_right = 2
	style_normal.corner_radius_bottom_left = 2
	style_normal.corner_radius_bottom_right = 2
	style_normal.border_width_left = 1
	style_normal.border_width_top = 1
	style_normal.border_width_right = 1
	style_normal.border_width_bottom = 1
	style_normal.border_color = color.darkened(0.6)  # Very subtle hint of color
	style_normal.content_margin_left = 10
	style_normal.content_margin_top = 5
	style_normal.content_margin_right = 10
	style_normal.content_margin_bottom = 5
	btn.add_theme_stylebox_override("normal", style_normal)

	# Hover state - slightly brighter
	var style_hover = style_normal.duplicate()
	style_hover.bg_color = Color(0.3, 0.3, 0.3, 1.0)
	style_hover.border_color = color.darkened(0.4)  # More visible color hint
	btn.add_theme_stylebox_override("hover", style_hover)

	# Pressed state
	var style_pressed = style_normal.duplicate()
	style_pressed.bg_color = Color(0.35, 0.35, 0.35, 1.0)
	style_pressed.border_color = color.darkened(0.2)
	btn.add_theme_stylebox_override("pressed", style_pressed)

	btn.add_theme_font_size_override("font_size", 13)
	btn.add_theme_color_override("font_color", Color(0.9, 0.9, 0.9, 1.0))

	return btn


## Create a popup menu for selecting brick types (supports dict submenus or flat array)
func create_brick_type_menu(category: String, data: Variant) -> PopupMenu:
	var popup = PopupMenu.new()
	popup.name = category + "Menu"
	popup.max_size = Vector2i(0, 1000) # Give more height for submenus

	if data is Array:
		var item_id = 0
		for i in range(data.size()):
			var item = data[i]
			var type_name = str(item)
			if type_name == "---":
				popup.add_separator()
			else:
				var item_data = _normalize_menu_item(item)
				var display_name = item_data.get("display", item_data.get("type", type_name))
				var actual_type = item_data.get("type", type_name)
				var icon = _get_icon(item_data.get("icon_type", actual_type))
				if icon:
					popup.add_icon_item(icon, display_name, item_id)
				else:
					popup.add_item(display_name, item_id)
				var item_index = popup.get_item_count() - 1
				popup.set_item_metadata(item_index, actual_type)
				var tooltip = item_data.get("tooltip", "")
				if not tooltip.is_empty():
					popup.set_item_tooltip(item_index, tooltip)
				if bool(item_data.get("disabled", false)) or _is_stub_item(actual_type):
					popup.set_item_disabled(item_index, true)
				item_id += 1
	elif data is Dictionary:
		# Categorized (Submenus)
		for cat_name in data.keys():
			var sub_types = data[cat_name]
			var sub_popup = PopupMenu.new()
			sub_popup.name = cat_name + "SubMenu"

			var sub_index = 0
			for i in range(sub_types.size()):
				var item = sub_types[i]
				var type_name = str(item)
				if type_name == "---":
					sub_popup.add_separator()
				else:
					var item_data = _normalize_menu_item(item)
					var display_name = item_data.get("display", item_data.get("type", type_name))
					var actual_type = item_data.get("type", type_name)
					var icon = _get_icon(item_data.get("icon_type", actual_type))
					if icon:
						sub_popup.add_icon_item(icon, display_name, sub_index)
					else:
						sub_popup.add_item(display_name, sub_index)
					var item_index = sub_popup.get_item_count() - 1
					sub_popup.set_item_metadata(item_index, actual_type)
					var tooltip = item_data.get("tooltip", "")
					if not tooltip.is_empty():
						sub_popup.set_item_tooltip(item_index, tooltip)
					if bool(item_data.get("disabled", false)) or _is_stub_item(actual_type):
						sub_popup.set_item_disabled(item_index, true)
					sub_index += 1

			popup.add_child(sub_popup)
			popup.add_submenu_item(cat_name, sub_popup.name)

	return popup

func _normalize_menu_item(item: Variant) -> Dictionary:
	if item is Dictionary:
		return item
	return {
		"type": str(item),
		"display": str(item),
		"icon_type": str(item),
		"tooltip": "",
		"disabled": false
	}

func _is_stub_item(type_name: String) -> bool:
	return type_name.contains("(stub)")

func _get_icon(brick_type: String) -> Texture2D:
	if not Engine.is_editor_hint(): return null
	var gui = EditorInterface.get_base_control()
	if gui:
		return BrickCatalog.resolve_editor_icon(gui, brick_type)
	return null

## Apply GDLink theme to GraphEdit
func apply_graph_edit_style(graph_edit: GraphEdit):
	var style_panel = StyleBoxFlat.new()
	style_panel.bg_color = COLOR_BACKGROUND
	graph_edit.add_theme_stylebox_override("panel", style_panel)

	# Grid colors
	graph_edit.add_theme_color_override("grid_major", Color(1, 1, 1, 0.1))
	graph_edit.add_theme_color_override("grid_minor", Color(1, 1, 1, 0.05))


