@tool
extends RefCounted

const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")

const EditorPalette = preload("res://addons/gdlink/editor/editor_palette.gd")

var _factory_ref: WeakRef
var _factory:
	get:
		return _factory_ref.get_ref()

func _init(factory) -> void:
	_factory_ref = weakref(factory)

## Tag an experimental (work in progress) brick in its title bar.
func _add_experimental_badge(titlebar: HBoxContainer, brick_type: String) -> void:
	if not BrickCatalog.is_experimental_brick(brick_type):
		return
	var badge := Label.new()
	badge.name = "ExperimentalBadge"
	badge.text = "(Experimental)"
	badge.tooltip_text = "Experimental: still in development; it may change or be incomplete."
	badge.add_theme_font_size_override("font_size", max(9, int(10 / _factory.editor_scale)))
	badge.add_theme_color_override("font_color", Color(1.0, 0.72, 0.3))
	badge.mouse_filter = Control.MOUSE_FILTER_PASS
	titlebar.add_child(badge)

func create_brick(brick_data: Dictionary, parent: Node):
	var category = brick_data.get("category", "")
	var brick_type = brick_data.get("brick_type", "")
	var position = brick_data.get("position", Vector2.ZERO)
	var properties = brick_data.get("properties", {})
	var start_expanded := bool(brick_data.get("expanded", false))

	# Gate bricks serialize a separate gate_type property so users can switch logic without rewiring.
	# Older scenes (and current UI) may desync brick_type from gate_type, so normalize them here.
	if category == "Gate":
		var prop_gate_type := str(properties.get("gate_type", "")).strip_edges()
		if prop_gate_type != "" and prop_gate_type != brick_type:
			brick_type = prop_gate_type
			brick_data["brick_type"] = prop_gate_type

	# Reject Unknown or invalid brick types
	if category == "" or brick_type == "" or brick_type == "Unknown":
		push_error("GDLink: A brick requires a category and a registered brick_type")
		return null

	# Check if brick config exists (check both category-specific and base type)
	if not _factory._has_brick_config(category, brick_type):
		push_error("GDLink: Refusing to create brick with unrecognized type: " + brick_type)
		return null

	# Create GraphNode
	var brick := BrickNode.new()
	# Use saved name if loading, otherwise generate UUID
	if brick_data.has("name"):
		brick.name = brick_data.get("name", "")  # Restore saved brick ID
	else:
		brick.name = "brick_" + str(Time.get_ticks_usec())  # New brick

	brick.enabled = brick_data.get("enabled", true) # Initialize enabled state
	var global_data = brick_data.get("global", {})
	brick.global_group = (global_data as Dictionary).duplicate(true) if global_data is Dictionary else {}

	# Initial title; updated when the user adds a name.
	var brick_name_str = brick_data.get("brick_name", "")
	var display_name = brick_name_str
	if display_name.length() > 36:
		display_name = display_name.substr(0, 36) + "..."

	# For Gate bricks, use the saved gate_type (e.g. "NAND") instead of brick_type ("AND")
	var title_type = brick_type
	if category == "Gate" and properties.has("gate_type"):
		var gt = properties["gate_type"]
		if gt is String and gt != "":
			title_type = gt
	if brick_name_str != "":
		brick.title = title_type + " - " + display_name
	else:
		brick.title = title_type

	# Add icon to titlebar
	var icon_titlebar = brick.get_titlebar_hbox()
	if icon_titlebar and parent is Control:
		var mapped_icon := BrickCatalog.get_brick_icon(brick_type)
		var icon_key = mapped_icon if not mapped_icon.is_empty() else brick_type
		# Fallback for unmapped Gate types
		if category == "Gate" and mapped_icon.is_empty():
			icon_key = "VisualShaderNodeGroup"

		var icon_texture = BrickCatalog.resolve_editor_icon(parent, icon_key)
		if icon_texture:
			var icon_rect = TextureRect.new()
			icon_rect.texture = icon_texture
			icon_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
			icon_rect.custom_minimum_size = Vector2(16 / _factory.editor_scale, 16 / _factory.editor_scale)
			icon_titlebar.add_child(icon_rect)
			icon_titlebar.move_child(icon_rect, 0) # Move icon to left side
		_add_experimental_badge(icon_titlebar, brick_type)

	brick.draggable = true
	brick.resizable = false # no manual resize: the resize handle gets in the way of the connection ports
	brick.selectable = true

	# Width Enforcement: Connect resized signal to safety clamp
	brick.resized.connect(_factory._on_brick_resized.bind(brick))
	brick.clip_contents = true  # Prevent content from expanding brick width

	# Set the fixed width before adding content, or GraphNode resizes to fit it.
	var category_width = EditorPalette.width_for(category, _factory.editor_scale)
	brick.required_width = category_width
	brick.custom_minimum_size.x = category_width
	brick.size.x = category_width

	# Apply the saved position when loading a saved graph.
	if typeof(position) == TYPE_VECTOR2 and position != Vector2.ZERO:
		brick.position_offset = position

	# Set slots based on category (grey theme with colored connector dots)
	var grey_color = Color("#606060")  # Slightly lighter grey for connections
	var connector_color = Color("#4A9EFF")  # Light blue for connector dots (alternate color for visibility)
	match category:
		"Listener":
			brick.set_slot(0, false, 0, Color.WHITE, true, 0, connector_color)
		"Gate":
			brick.set_slot(0, true, 0, connector_color, true, 0, connector_color)
		"Executor":
			brick.set_slot(0, true, 0, connector_color, false, 0, Color.WHITE)

	var verbose_saved := bool(properties.get("verbose", brick_data.get("debug_verbose", false)))
	properties["verbose"] = verbose_saved

	# Store metadata
	brick.category = category
	brick.brick_type = brick_type  # Also store as brick_type for consistency
	brick.brick_name = brick_name_str # Initialize name metadata
	brick.properties = properties
	brick.debug_verbose = verbose_saved
	# Store dimension so we know if this is a 2D or 3D brick on reload
	# Use stored dimension if loading, otherwise use current selection
	var dimension_to_store = str(brick_data.get("dimension", ""))
	if dimension_to_store.is_empty():
		if brick_type.ends_with("2D") or brick_type == "Particle":
			dimension_to_store = "2D"
		elif brick_type.ends_with("3D"):
			dimension_to_store = "3D"
		else:
			dimension_to_store = _factory.selected_dimension
	brick.dimension = dimension_to_store
	# Update _factory.selected_dimension so property controls use the correct axis count
	_factory.selected_dimension = dimension_to_store

	# Header layout. GraphNode slots are indexed by child order (child 0 = slot 0), and the ports
	# need a control that stays visible when the brick is minimized (Minimize hides ContentContainer).
	# So child 0 is a HeaderContainer VBox that holds the Name field: it anchors the ports, gives the
	# slot its height, and stays visible when the brick is minimized.

	var port_placeholder = VBoxContainer.new()
	port_placeholder.name = "HeaderContainer"
	# The VBox sizes to its children, which gives the slot its height.
	port_placeholder.mouse_filter = Control.MOUSE_FILTER_IGNORE
	brick.add_child(port_placeholder)

	var content = VBoxContainer.new()
	content.name = "ContentContainer"
	content.add_theme_constant_override("separation", int(2 / _factory.editor_scale)) # tight vertical packing (2px gap)
	brick.add_child(content)

	# The enable/disable checkbox is in the title bar (see the end of this function).


	# Add Name field (user-defined label for organization)
	# Include for: Listeners, Executors, and complex Gates (GDScript, State)
	# Exclude for: simple logic gates (AND, OR, XOR, NAND, NOR)
	var complex_gates = ["GDScript", "State"]
	var should_add_name_field = (category != "Gate") or (brick_type in complex_gates)

	if should_add_name_field:
		var name_container = HBoxContainer.new()
		name_container.name = "HeaderContent" # Tag for finding it on minimize
		var name_label = Label.new()
		name_label.text = "Name:"
		name_label.custom_minimum_size = Vector2(60 / _factory.editor_scale, 0)
		name_container.add_child(name_label)

		var name_edit = LineEdit.new()
		name_edit.name = "BrickNameEdit"
		name_edit.text = brick_data.get("brick_name", "")  # User-friendly name
		name_edit.placeholder_text = "Label this brick..."
		name_edit.tooltip_text = "Give this brick a descriptive name for organization"
		name_edit.custom_minimum_size.x = 80 / _factory.editor_scale
		name_edit.expand_to_text_length = false # keep the brick from growing with the text
		name_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL

		# Update title when name changes
		name_edit.text_changed.connect(func(new_text: String):
			var current_brick_type = brick.brick_type
			var display_text = new_text

			# Truncate title text to prevent GraphNode expansion
			if display_text.length() > 36:
				display_text = display_text.substr(0, 36) + "..."

			if new_text.strip_edges() != "":
				brick.title = current_brick_type + " - " + display_text
			else:
				brick.title = current_brick_type
			# Store name in metadata for persistence
			brick.brick_name = new_text
			# Emit signal so editor knows to save
			_factory.property_changed.emit(brick)
		)

		name_container.add_child(name_edit)

		# Add to the header container, not the collapsible content
		port_placeholder.add_child(name_container)

		# A small spacer separates the name from the content
		var gap = Control.new()
		gap.custom_minimum_size = Vector2(0,
				4 / _factory.editor_scale) # 4px gap per request "1 or 2 px" (using 4 for visibility/clickability)
		gap.mouse_filter = Control.MOUSE_FILTER_IGNORE
		port_placeholder.add_child(gap)
	else:
		# For gates (no name field), we still need the HeaderContainer to have height for slots.
		# Add a mandatory spacer control to ensure slots have a target area.
		# Same structure as listeners: a spacer plus a separate gap.
		var spacer = Control.new()
		spacer.name = "HeaderContent"  # Tag as HeaderContent
		spacer.custom_minimum_size = Vector2(0, 30 / _factory.editor_scale) # Match typical LineEdit height
		spacer.mouse_filter = Control.MOUSE_FILTER_IGNORE
		port_placeholder.add_child(spacer)

		# Add same 4px gap as listeners to ensure identical structure
		var gap = Control.new()
		gap.custom_minimum_size = Vector2(0, 4 / _factory.editor_scale)
		gap.mouse_filter = Control.MOUSE_FILTER_IGNORE
		port_placeholder.add_child(gap)


	var config: Dictionary = _factory._get_effective_brick_config(category, brick_type)
	_factory._prepare_brick_property_values(config, properties, brick_data, brick_type)
	brick.lazy_property_config = config

	if start_expanded:
		_factory._build_brick_property_controls(brick, content, config, properties, brick_data, brick_type)
	else:
		brick.controls_built = false
	if start_expanded:
		_factory._ensure_brick_controls_ready(brick, content)
	else:
		brick.controls_ready = false

	# Add compact control buttons in header area (GDLink style)
	var button_container = HBoxContainer.new()
	button_container.name = "BrickButtons"
	button_container.alignment = BoxContainer.ALIGNMENT_END
	button_container.add_theme_constant_override("separation", int(4 / _factory.editor_scale))
	button_container.size_flags_vertical = Control.SIZE_SHRINK_CENTER  # Prevent container stretch

	# Debug toggle button (ladybug icon)
	if _factory._should_show_debug_toggle(brick_type):
		var debug_toggle = Button.new()
		debug_toggle.name = "DebugToggle"
		debug_toggle.toggle_mode = true
		var debug_pressed := bool(brick.debug_verbose)
		debug_toggle.button_pressed = debug_pressed
		debug_toggle.tooltip_text = "Toggle verbose debug output (shows in Visual Debug console)"
		debug_toggle.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		# Not flat: the stylebox overrides are what show the toggle state
		debug_toggle.flat = false
		# Try to load the ladybug icon from EditorIcons
		if Engine.is_editor_hint():
			var editor_base = EditorInterface.get_base_control()
			if editor_base:
				var bug_icon = editor_base.get_theme_icon("Debug", "EditorIcons")
				if bug_icon:
					debug_toggle.icon = bug_icon
		debug_toggle.custom_minimum_size = Vector2(24 / _factory.editor_scale, 22 / _factory.editor_scale)
		# Icon color: muted gray when OFF, bright amber when ON
		debug_toggle.add_theme_color_override("icon_normal_color", Color(0.5, 0.5, 0.5, 0.6))
		debug_toggle.add_theme_color_override("icon_hover_color", Color(0.7, 0.6, 0.3, 0.9))
		debug_toggle.add_theme_color_override("icon_pressed_color", Color(1.0, 0.7, 0.1, 1.0))
		debug_toggle.add_theme_color_override("icon_hover_pressed_color", Color(1.0, 0.8, 0.2, 1.0))
		# Style: dark/transparent when OFF, amber background when ON
		var debug_style_off = StyleBoxFlat.new()
		debug_style_off.bg_color = Color(0.2, 0.2, 0.2, 0.3)
		debug_style_off.set_corner_radius_all(3)
		debug_style_off.content_margin_left = 2
		debug_style_off.content_margin_right = 2
		debug_style_off.content_margin_top = 1
		debug_style_off.content_margin_bottom = 1
		debug_toggle.add_theme_stylebox_override("normal", debug_style_off)
		var debug_style_hover = debug_style_off.duplicate()
		debug_style_hover.bg_color = Color(0.35, 0.3, 0.15, 0.5)
		debug_toggle.add_theme_stylebox_override("hover", debug_style_hover)
		var debug_style_on = StyleBoxFlat.new()
		debug_style_on.bg_color = Color(0.5, 0.35, 0.05, 0.85)
		debug_style_on.border_color = Color(1.0, 0.7, 0.1, 0.9)
		debug_style_on.set_border_width_all(1)
		debug_style_on.set_corner_radius_all(3)
		debug_style_on.content_margin_left = 2
		debug_style_on.content_margin_right = 2
		debug_style_on.content_margin_top = 1
		debug_style_on.content_margin_bottom = 1
		debug_toggle.add_theme_stylebox_override("pressed", debug_style_on)
		var debug_style_on_hover = debug_style_on.duplicate()
		debug_style_on_hover.bg_color = Color(0.55, 0.4, 0.1, 0.9)
		debug_toggle.add_theme_stylebox_override("hover_pressed", debug_style_on_hover)
		debug_toggle.toggled.connect(func(pressed):
			# Write into properties dict (same path C++ reads from)
			var props = brick.properties
			props["verbose"] = pressed
			brick.properties = props
			brick.debug_verbose = pressed
			_factory.property_changed.emit(brick)
		)
		button_container.add_child(debug_toggle)
		var debug_index: Dictionary = brick.get_meta("_debug_control_index", {})
		debug_index["brick"] = debug_toggle
		brick.set_meta("_debug_control_index", debug_index)

	# Global button: lit when the brick is a Global copy; opens the Global / States choice.
	var global_btn := Button.new()
	global_btn.name = "GlobalButton"
	global_btn.text = "Global"
	global_btn.focus_mode = Control.FOCUS_NONE
	global_btn.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	global_btn.add_theme_font_size_override("font_size", max(10, int(11 / _factory.editor_scale)))
	global_btn.pressed.connect(func(): _factory.global_requested.emit(brick), CONNECT_DEFERRED)
	button_container.add_child(global_btn)
	_factory.update_global_button(brick, global_btn)

	# Enable/Disable checkbox - controls whether brick runs at runtime
	var enable_checkbox = CheckBox.new()
	enable_checkbox.name = "EnableCheckbox"
	enable_checkbox.button_pressed = brick_data.get("enabled", true)
	enable_checkbox.text = ""  # No text label for compact header
	enable_checkbox.tooltip_text = "Enable/disable this brick at runtime"
	enable_checkbox.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	# Connect signal to update metadata immediately
	enable_checkbox.toggled.connect(func(pressed):
		brick.enabled = pressed
		_factory.property_changed.emit(brick)
	)
	button_container.add_child(enable_checkbox)



	# Minimize button - wrapped in MarginContainer with vertical margins for visual gap
	var minimize_wrapper = MarginContainer.new()
	minimize_wrapper.add_theme_constant_override("margin_top", int(3 / _factory.editor_scale))
	minimize_wrapper.add_theme_constant_override("margin_bottom", int(3 / _factory.editor_scale))
	var minimize_btn = Button.new()
	minimize_btn.name = "MinimizeButton"
	minimize_btn.text = "-"
	minimize_btn.custom_minimum_size = Vector2(20 / _factory.editor_scale, 20 / _factory.editor_scale)
	minimize_btn.flat = false  # Solid background for visibility
	minimize_btn.tooltip_text = "Minimize"
	minimize_wrapper.add_child(minimize_btn)
	button_container.add_child(minimize_wrapper)

	# Store expanded state - default collapsed, but respect saved expanded state
	brick.expanded = start_expanded

	# Connect minimize toggle
	minimize_btn.pressed.connect(func():
		_factory._toggle_brick_minimize(brick, minimize_btn, content)
	, CONNECT_DEFERRED)

	# If starting collapsed, apply the collapse logic immediately
	if not start_expanded:
		_factory._apply_brick_expanded_state(brick, minimize_btn, content, false)
	else:
		_factory._apply_brick_expanded_state(brick, minimize_btn, content, true)

	# Close button - wrapped in MarginContainer with margins for visual gap
	var close_wrapper = MarginContainer.new()
	close_wrapper.add_theme_constant_override("margin_top", int(3 / _factory.editor_scale))
	close_wrapper.add_theme_constant_override("margin_bottom", int(3 / _factory.editor_scale))
	close_wrapper.add_theme_constant_override("margin_right", int(4 / _factory.editor_scale))
	var close_btn = Button.new()
	close_btn.name = "CloseButton"
	close_btn.text = "x"
	close_btn.custom_minimum_size = Vector2(18 / _factory.editor_scale, 18 / _factory.editor_scale)
	close_btn.flat = false  # Solid background for visibility
	close_btn.tooltip_text = "Delete brick"
	close_wrapper.add_child(close_btn)
	button_container.add_child(close_wrapper)

	# Emit signal when close button clicked - let editor handle deletion with undo
	# NOTE: Do NOT call queue_free here - editor's _delete_brick_with_undo handles it
	close_btn.pressed.connect(func():
		_factory.brick_deleted.emit(brick)
	, CONNECT_DEFERRED)

	# Add button container to brick header area (GDLink style)
	# Prefer the title bar HBox (Godot 4).
	var titlebar_hbox = brick.get_titlebar_hbox()
	if titlebar_hbox:
		# Add to the title bar
		titlebar_hbox.add_child(button_container)
		# Buttons are added to the end (right side) of the titlebar
	else:
		brick.move_child(button_container, 0)

	# Configure the slots on the header container (child 0).
	# Connections stay visible when the content is minimized.
	# Port type 0 = Logic Connection
	var port_color = Color("#507c99") # Standard blueish connection color

	if category == "Listener":
		# Listener: Output only (Right)
		brick.set_slot(0, false, 0, port_color, true, 0, port_color)
	elif category == "Gate":
		# Gate: Input (Left) and Output (Right)
		brick.set_slot(0, true, 0, port_color, true, 0, port_color)
	elif category == "Executor":
		# Executor: Input only (Left)
		brick.set_slot(0, true, 0, port_color, false, 0, port_color)


	# Apply styling
	apply_brick_style(brick, category)

	# Apply custom color if saved
	var custom_color = brick_data.get("brick_color", null)
	if custom_color:
		# Convert string to color if needed (JSON serialization)
		if custom_color is String:
			custom_color = Color(custom_color)

		# Set metadata
		brick.brick_color = custom_color

		# Apply to specific stylebox
		var style_panel = brick.get_theme_stylebox("panel").duplicate()
		if style_panel is StyleBoxFlat:
			style_panel.border_color = custom_color
			style_panel.set_border_width(SIDE_LEFT, 5)
			# Tint background slightly
			style_panel.bg_color = Color("#1E1E1E").blend(custom_color * 0.15)
			brick.add_theme_stylebox_override("panel", style_panel)

		# Also apply to SELECTED panel (Keep blue border, but inherit custom background tint)
		var style_panel_selected = brick.get_theme_stylebox("panel_selected").duplicate()
		if style_panel_selected is StyleBoxFlat:
			# Keep selection border color (blue) but update background to match painted color
			style_panel_selected.bg_color = Color("#1E1E1E").blend(custom_color * 0.15).lightened(0.05)
			brick.add_theme_stylebox_override("panel_selected", style_panel_selected)

		var style_title = brick.get_theme_stylebox("titlebar").duplicate()
		if style_title is StyleBoxFlat:
			style_title.bg_color = custom_color.darkened(0.6)
			style_title.border_color = custom_color
			brick.add_theme_stylebox_override("titlebar", style_title)

		# Also apply to SELECTED titlebar
		var style_title_selected = brick.get_theme_stylebox("titlebar_selected").duplicate()
		if style_title_selected is StyleBoxFlat:
			# Mix selection blue with custom color for titlebar background
			style_title_selected.bg_color = custom_color.darkened(0.6).blend(_factory.selection_color * 0.3)
			# The selection border is left as the theme draws it.
			brick.add_theme_stylebox_override("titlebar_selected", style_title_selected)

	# Add to parent and position
	parent.add_child(brick)
	if typeof(position) == TYPE_VECTOR2:
		brick.position_offset = position

	# Add padding to the bottom of the content container
	var bottom_padding = Control.new()
	bottom_padding.name = "BottomPadding"
	bottom_padding.custom_minimum_size.y = 8 # 8px bottom padding
	content.add_child(bottom_padding)


	# Set the width again: GraphNode resizes itself in add_child. The height is worked out by the layout pass
	# (reset_size), which runs right after the bricks are created; nothing here waits for a frame.
	var saved_size = brick_data.get("size", Vector2(category_width, 0))
	if saved_size == Vector2.ZERO:
		saved_size = Vector2(category_width, 0) # Fallback
	if not start_expanded:
		saved_size = Vector2(category_width, 48 / _factory.editor_scale)

	brick.custom_minimum_size = Vector2(category_width, 0)
	brick.size = saved_size

	# Restore user_hidden state
	var user_hidden = brick_data.get("user_hidden", false)
	brick.user_hidden = user_hidden
	if user_hidden:
		brick.visible = false

	# Initial conditional visibility pass: hides empty pack_group rows (e.g. all
	# advanced_tuning properties) without waiting for a user interaction.
	# Without this the brick shows phantom vertical space on first load.
	var content_box := brick.get_node_or_null("ContentContainer")
	if content_box and start_expanded:
		_factory._update_conditional_visibility(brick, content_box, brick.properties)

	# Connect resize signal to enforce width constraint
	_factory.enforce_brick_width(brick)

	_factory.brick_created.emit(brick)
	return brick

func apply_brick_style(brick: BrickNode, category: String):
	# Grey theme - all categories use same grey styling
	var grey_color = BrickCatalog.COLORS.get(category, Color("#3C3C3C"))  # Fallback to grey for unknown categories
	var grey_border = Color("#606060")  # Slightly lighter grey for borders

	# Thicker grey left border
	var style_panel = StyleBoxFlat.new()
	style_panel.bg_color = Color("#1E1E1E")  # Darker background
	style_panel.border_color = grey_border
	style_panel.set_border_width_all(1)
	style_panel.set_border_width(SIDE_LEFT, 5)  # Thick left border
	style_panel.corner_radius_bottom_left = 4
	style_panel.corner_radius_bottom_right = 4

	# Grey title bar
	var style_title = StyleBoxFlat.new()
	style_title.bg_color = grey_color.darkened(0.6)
	style_title.border_color = grey_border
	style_title.set_border_width(SIDE_BOTTOM, 2)
	style_title.corner_radius_top_left = 4
	style_title.corner_radius_top_right = 4

	# Normal panel style
	brick.add_theme_stylebox_override("panel", style_panel)

	# Selected panel style - prominent selection highlighting with customizable color
	var style_panel_selected = style_panel.duplicate()
	style_panel_selected.border_color = _factory.selection_color  # Customizable selection color
	style_panel_selected.set_border_width_all(2)  # Thicker borders all around
	style_panel_selected.set_border_width(SIDE_LEFT, 8)  # Even thicker left border when selected
	style_panel_selected.bg_color = Color("#1E1E1E").blend(_factory.selection_color * 0.15)  # Subtle background tint
	brick.add_theme_stylebox_override("panel_selected", style_panel_selected)

	# Normal title bar style
	brick.add_theme_stylebox_override("titlebar", style_title)

	# Selected title bar style - prominent selection highlighting
	var style_title_selected = style_title.duplicate()
	style_title_selected.bg_color = _factory.selection_color.darkened(0.7)  # Selection color background
	style_title_selected.border_color = _factory.selection_color  # Selection color border
	style_title_selected.set_border_width(SIDE_BOTTOM, 3)  # Thicker bottom border
	brick.add_theme_stylebox_override("titlebar_selected", style_title_selected)
