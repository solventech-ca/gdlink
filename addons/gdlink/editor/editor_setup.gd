@tool
extends RefCounted

## Assemble the panel in dependency order. Providers read the current editor state at call time.
const StatePanel = preload("res://addons/gdlink/editor/states/state_panel.gd")
const EditorPalette = preload("res://addons/gdlink/editor/editor_palette.gd")

static func build(editor) -> void:
	# Main VBox layout — stacks toolbar, state panel, graph vertically
	var main_vbox = VBoxContainer.new()
	main_vbox.name = "MainVBox"
	main_vbox.set_anchors_preset(Control.PRESET_FULL_RECT)
	main_vbox.add_theme_constant_override("separation", 2)
	editor.add_child(main_vbox)
	_wire_commands(editor)
	_build_toolbar(editor, main_vbox)
	_build_graph(editor, main_vbox)
	_wire_menus(editor)
	_build_watermark(editor)
	# --- Per-column add buttons ---
	editor.toolbar_view._create_column_add_button("Listener", EditorPalette.COLOR_SENSOR)
	editor.toolbar_view._create_column_add_button("Gate", EditorPalette.COLOR_CONTROLLER)
	editor.toolbar_view._create_column_add_button("Executor", EditorPalette.COLOR_EXECUTOR)
	_build_variables(editor)
	# Apply styling
	editor.ui_components.apply_graph_edit_style(editor.graph_edit)

	# Connection hover color: white, for contrast
	editor.graph_edit.add_theme_color_override("connection_hover_tint_color", Color.WHITE)

static func _wire_commands(editor) -> void:
	editor.edits.setup({
		"graph_edit": func(): return editor.graph_edit,
		"brick_factory": func(): return editor.brick_factory,
		"selected_bricks": func(): return editor.selected_bricks,
		"selected_frames": func(): return editor.selected_frames,
		"state_panel": func(): return editor.state_panel,
		"editing_node": func(): return editor._editing_node,
		"state_metadata": func(): return editor._state_metadata,
		"connection_manager": func(): return editor.connection_manager,
		"plugin": func(): return editor.editor_plugin,
		"persistence": func(): return editor.persistence_manager,
		"variable_host": editor.clipboard_variable_node,
		"selected_object": func(): return editor.selected_object,
	}, {
		"mark_dirty": editor._mark_edit_dirty,
		"mark_scene_unsaved": editor._mark_scene_as_unsaved,
		"is_runtime_node": editor._is_runtime_node,
		"frames_cleared": editor.state_lanes._clear_graph_frames,
		"paste_columns_begin": editor.columns.paste_columns_begin,
		"paste_place": editor.columns.paste_place,
		"align_columns": editor.columns.layout_bricks,
		"frames_refresh": func(): editor.state_lanes._update_graph_frames(),
		"local_variables_changed": func():
			if editor.local_vars_panel and editor.local_vars_panel.has_method("refresh"):
				editor.local_vars_panel.refresh(),
		"wire_properties": editor._connect_property_signals,
		"place_new_brick": editor.columns.place_new_brick,
		"show_added": func(bricks: Array): editor.view_focus.show_added(bricks),
		"reposition_column": editor.columns.reposition,
		"edge_connected": editor._on_edge_connected,
		"edge_disconnected": editor._on_edge_disconnected,
		"flow_sweep_changed": editor.visual_debug.invalidate_flow_sweep,
		"clear_selection": editor._clear_edit_selection,
		"brick_removed": editor.columns.brick_removed,
		"selection_deleted": editor._on_selection_deleted,
		"frame_deleted": editor.state_lanes.forget_frame,
		"dots_changed": editor.state_lanes._update_state_panel_dots,
		"save": editor.loader.save_bricks,
		"frames_changed": func(): editor.state_lanes._update_graph_frames(),
		"relayout_deferred": editor._relayout_for_view_mode_deferred,
		"record_undo_delta": editor.history._record_edit_undo_delta,
		"snapshot": editor.history._serialize_graph_state,
		# Every recorded graph edit first carries over to the Global groups it touched (one undo step for both).
		"record_undo": func(description: String, state_before: Dictionary):
			editor.global_bricks.follow(state_before)
			editor.history._record_edit_undo(description, state_before),
		"store_hidden_edges": editor.state_view.store_hidden_edges,
		"restore_hidden_edges": editor.state_view.restore_hidden_edges,
		"refresh_visibility": func():
			if editor.state_panel:
				editor.call_deferred("_on_visible_states_changed", editor.state_panel.get_visible_mask()),
	})

static func _build_toolbar(editor, main_vbox: VBoxContainer) -> void:
	# Main toolbar: built, wired and laid out by ToolbarView; the editor supplies its commands.
	editor.toolbar_view.setup({"graph_edit": func(): return editor.graph_edit,
		"plugin": func(): return editor.editor_plugin}, {
		"popout": editor.dock._on_popout_pressed,
		"clear": editor.dialogs._on_clear_pressed,
		"fps_toggled": editor._on_fps_toggled,
		"rename_runtime": editor.dialogs._on_rename_runtime_pressed,
		"vars": editor._on_vars_pressed,
		"add_brick_menu": editor.dialogs._add_brick_menu,
		"refresh": editor._on_refresh_pressed,
		"toggle_expand_all": editor.edits.toggle_expand_all,
		"hidden_brick_count": editor.edits.hidden_brick_count,
	})
	var toolbar: HBoxContainer = editor.toolbar_view.build_main_toolbar(main_vbox, editor.ui_components)
	editor.fps_display_enabled = ProjectSettings.get_setting("gdlink/debug/show_fps", false)
	var label_node = toolbar.get_node("SelectedNodeLabel")
	if label_node:
		editor.set_meta("selected_node_label", label_node)

	# Create State Panel (fills available width, wraps state buttons)
	editor.state_panel = StatePanel.new()
	editor.state_panel.editor_scale = editor.palette.editor_scale
	editor.state_panel.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	main_vbox.add_child(editor.state_panel)

	# Shown when the edited graph has bricks this build cannot load (they are kept, see PersistenceManager).
	editor.unloaded_notice = Label.new()
	editor.unloaded_notice.name = "UnloadedBricksNotice"
	editor.unloaded_notice.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	editor.unloaded_notice.add_theme_color_override("font_color", Color("#ffcc66"))
	editor.unloaded_notice.visible = false
	main_vbox.add_child(editor.unloaded_notice)

	editor.state_panel.visible_states_changed.connect(editor._on_visible_states_changed)
	editor.state_panel.initial_state_changed.connect(editor._on_initial_state_changed)
	editor.state_panel.active_edit_state_changed.connect(editor.state_lanes._on_active_edit_state_changed)

	# Connect the Side-by-Side button in the State panel (the panel builds it when it is ready)
	if editor.state_panel.is_node_ready():
		editor._connect_view_mode_button()
	else:
		editor.state_panel.ready.connect(editor._connect_view_mode_button, CONNECT_ONE_SHOT)

static func _build_graph(editor, main_vbox: VBoxContainer) -> void:
	# Create GraphCanvas (fills remaining space)
	var graph_canvas = Control.new()
	graph_canvas.name = "GraphCanvas"
	graph_canvas.size_flags_vertical = Control.SIZE_EXPAND_FILL
	graph_canvas.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	graph_canvas.mouse_filter = Control.MOUSE_FILTER_IGNORE
	main_vbox.add_child(graph_canvas)

	# Create GraphEdit
	editor.graph_edit = GraphEdit.new()
	editor.state_view.graph_edit = editor.graph_edit
	editor.state_lanes.setup(editor.graph_edit, editor.state_panel, {
		"editing_node": func(): return editor._editing_node,
		"state_metadata": func(): return editor._state_metadata,
		"selected_frames": func(): return editor.selected_frames,
		"metrics": editor.palette.metrics,
	}, {
		"refresh_visibility": editor._on_visible_states_changed,
		"filter_connections": editor.state_view.filter_connections,
		"align_columns": editor.columns.layout_bricks,
		"frame_input": editor.input_router.frame_input,
		"deselect_frame": func(frame): editor.selected_frames.erase(frame),
	})
	editor.graph_edit.set_anchors_preset(Control.PRESET_FULL_RECT)
	editor.graph_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	editor.graph_edit.size_flags_vertical = Control.SIZE_EXPAND_FILL
	editor.graph_edit.mouse_filter = Control.MOUSE_FILTER_STOP # Force input handling
	editor.graph_edit.right_disconnects = true
	editor.graph_edit.show_zoom_label = true
	editor.graph_edit.show_arrange_button = false
	editor.graph_edit.minimap_enabled = false
	editor.graph_edit.show_grid = false
	graph_canvas.add_child(editor.graph_edit) # Add to canvas
	var editor_settings: EditorSettings = null
	if Engine.is_editor_hint() and Engine.has_singleton("EditorInterface"):
		editor_settings = Engine.get_singleton("EditorInterface").get_editor_settings()
	editor.view_focus.setup(editor.graph_edit, editor_settings)
	editor.view_focus.overlay_insets = editor._graph_overlay_insets

	# Hide the built-in GraphEdit toolbar; its controls are in the Controls menu
	var menu_hbox = editor.graph_edit.get_menu_hbox()
	if menu_hbox:
		menu_hbox.visible = false

	# Connect GraphEdit selection/interaction signals (Safely)
	if not editor.graph_edit.connection_request.is_connected(editor._on_connection_request):
		editor.graph_edit.connection_request.connect(editor._on_connection_request)
	if not editor.graph_edit.disconnection_request.is_connected(editor._on_disconnection_request):
		editor.graph_edit.disconnection_request.connect(editor._on_disconnection_request)
	if not editor.graph_edit.node_selected.is_connected(editor._on_node_selected):
		editor.graph_edit.node_selected.connect(editor._on_node_selected)
	if not editor.graph_edit.node_deselected.is_connected(editor._on_node_deselected):
		editor.graph_edit.node_deselected.connect(editor._on_node_deselected)
	if not editor.graph_edit.delete_nodes_request.is_connected(editor._on_delete_nodes_request):
		editor.graph_edit.delete_nodes_request.connect(editor._on_delete_nodes_request)
	if not editor.graph_edit.gui_input.is_connected(editor.input_router.graph_input):
		editor.graph_edit.gui_input.connect(editor.input_router.graph_input)
	if not editor.graph_edit.end_node_move.is_connected(editor._on_brick_drag_end):
		editor.graph_edit.end_node_move.connect(editor._on_brick_drag_end)
	editor.property_edits.setup()

static func _wire_menus(editor) -> void:
	editor.dock.setup(editor, func(): return editor.editor_plugin, func(): return editor.selected_object)
	editor.visual_debug.setup(editor.graph_edit, editor.editor_plugin, func(): return editor.selected_bricks,
		func(): return editor.selected_object,
		func(): return editor.visible and editor.is_visible_in_tree())
	editor.visual_debug._load_visual_debug_prefs()
	var debug_menu_button: Button = editor.visual_debug._make_debug_menu_button()
	editor.visual_debug._debug_menu_button = debug_menu_button
	debug_menu_button.pressed.connect(editor.visual_debug._on_debug_pressed)

	# PRESETS menu: reusable brick layouts from addons/gdlink/presets and gdlink_presets/
	editor.presets.setup(editor.editor_plugin, {
		"editing_node": func(): return editor._editing_node,
		"clipboard": func(): return editor.clipboard_data,
		"selected_bricks": func(): return editor.selected_bricks,
		"selected_frames": func(): return editor.selected_frames,
		"dialog_parent": func(): return editor,
	}, {
		"copy_selection": editor._on_copy_pressed,
		"insert_preset": editor._insert_preset,
	})
	var preset_menu_button: MenuButton = editor.presets._make_preset_menu_button()
	editor.presets._preset_menu_button = preset_menu_button

	editor.context_menus.setup(func(): return editor, {
		"copy": editor._on_copy_pressed,
		"paste": editor._on_paste_pressed,
		"add_to_presets": editor._add_selection_to_presets,
		"color": editor.dialogs._show_color_picker,
		"rename_state": editor.dialogs._show_rename_dialog,
		"delete_frames": editor.edits.delete_selected_frames,
		"delete_bricks": editor.edits.delete_selected_bricks,
		"copy_executor_id": editor._copy_executor_id_to_clipboard,
		"create_brick": editor.edits.create_brick_at,
		"modify_state": editor.edits.modify_selected_bricks_state,
		"add_brick_menu": editor.dialogs._add_brick_menu,
	})
	# Toolbar left group, inserted before spacer_left in this order: Controls, Debug, Presets, Tutorials.
	editor.toolbar_view.add_left_group(debug_menu_button, preset_menu_button, editor.GDLINK_TUTORIALS_URL)

static func _build_watermark(editor) -> void:
	# Add logo + version watermark in bottom left corner
	var watermark_container = HBoxContainer.new()
	watermark_container.name = "WatermarkContainer"
	watermark_container.anchor_left = 0
	watermark_container.anchor_top = 1
	watermark_container.anchor_right = 0
	watermark_container.anchor_bottom = 1
	watermark_container.offset_left = 10
	watermark_container.offset_top = -62
	watermark_container.offset_right = 300
	watermark_container.offset_bottom = -38
	watermark_container.mouse_filter = Control.MOUSE_FILTER_IGNORE
	watermark_container.add_theme_constant_override("separation", 6)

	# Logo icon
	var logo_path = "res://addons/gdlink/editor/gdlink_logo.png"
	var logo_texture = load(logo_path) if ResourceLoader.exists(logo_path) else null
	if logo_texture:
		var logo_icon = TextureRect.new()
		logo_icon.name = "WatermarkLogo"
		logo_icon.texture = logo_texture
		logo_icon.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		logo_icon.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		logo_icon.custom_minimum_size = Vector2(50, 50)
		logo_icon.size = Vector2(50, 50)
		logo_icon.modulate = Color(1, 1, 1, 0.7)
		logo_icon.mouse_filter = Control.MOUSE_FILTER_IGNORE
		watermark_container.add_child(logo_icon)

	watermark_container.add_child(editor._make_version_label())

	editor.graph_edit.add_child(watermark_container)
	editor.call_deferred("_refresh_version_watermark")

static func _build_variables(editor) -> void:
	var panel = load("res://addons/gdlink/editor/variables/local_variables_panel.gd").new()
	editor.local_vars_panel = panel
	panel.name = "LocalVariablesPanel"
	panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN

	# Connect signals
	var refresh = func():
		editor.brick_factory.clear_variable_picker_cache()
		editor.brick_factory.refresh_variable_pickers(editor.graph_edit)
		editor.loader.save_bricks()
		editor._mark_scene_as_unsaved()
	panel.variable_changed.connect(refresh.unbind(2))
	panel.variable_deleted.connect(refresh.unbind(1))
	panel.variable_renamed.connect(func(old_name, new_name, _value):
		editor.edits.rename_local_variable(old_name, new_name)
	)

	# Add to overlay container (sibling of graph_edit) for static HUD positioning
	var overlay = editor.graph_edit.get_parent()
	if overlay:
		overlay.add_child(panel)
	else:
		editor.graph_edit.add_child(panel)

	# Layout with DPI scaling
	var panel_width = 250 / editor.palette.editor_scale
	var panel_min_height = 40 / editor.palette.editor_scale
	var edge_margin = 30 / editor.palette.editor_scale
	var top_margin = 40 / editor.palette.editor_scale
	var bottom_offset = 230 / editor.palette.editor_scale

	panel.custom_minimum_size = Vector2(panel_width, panel_min_height)
	panel.set_anchors_preset(Control.PRESET_TOP_RIGHT)
	panel.offset_right = -edge_margin
	panel.offset_left = -(panel_width + edge_margin)
	panel.offset_top = top_margin
	panel.offset_bottom = bottom_offset
	panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	panel.visible = false  # Start hidden — toggle via Vars button

	if panel.has_method("set_editor_scale"):
		panel.set_editor_scale(editor.palette.editor_scale)
	if panel.has_method("lock_position"):
		panel.call_deferred("lock_position")
	panel.call_deferred("refresh_layout")
