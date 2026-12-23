@tool
extends Control
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## LogicBricksEditor - Main editor UI for GDLink
## Manages GraphEdit-based brick editor with GDLink visual design

signal object_selected(object: Node)
signal bricks_changed()

const BrickFactory = preload("res://addons/gdlink/editor/bricks/brick_factory.gd")
# Help links shown in the toolbar and under Project > Tools (one place for both).
const GDLINK_TUTORIALS_URL := "https://gdlink.solventech.ca/#learn"
const GDLINK_GUIDE_URL := "https://gdlink.solventech.ca/guide/"
const ConnectionManager = preload("res://addons/gdlink/editor/graph/connection_manager.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const UIComponents = preload("res://addons/gdlink/editor/ui_components.gd")
const ConnectionInput = preload("res://addons/gdlink/editor/graph/connection_input.gd")
const GraphClipboard = preload("res://addons/gdlink/editor/clipboard/graph_clipboard.gd")
const EditorLayout = preload("res://addons/gdlink/editor/graph/editor_layout.gd")
const UndoRedoManager = preload("res://addons/gdlink/editor/graph/undo_redo_manager.gd")
# LocalVariablesPanel loaded dynamically to avoid cyclic dependency
const StatePanel = preload("res://addons/gdlink/editor/states/state_panel.gd")

# Core components
var graph_edit: GraphEdit
var local_vars_panel: Control # Typed as Control to avoid circular dependency with class naming
var brick_factory: BrickFactory
var connection_manager: ConnectionManager
var persistence_manager: PersistenceManager
var ui_components: UIComponents
var state_panel: StatePanel
var unloaded_notice: Label  # shown when the edited graph has bricks this build cannot load
var _native_metadata = null

# Per-node undo/redo managers
var undo_managers: Dictionary = {}  # {node_instance_id: UndoRedoManager}
var current_undo_manager: UndoRedoManager = null

# Editor state
var selected_object: Node = null
var selected_object_dimension: String = ""  # "2D" / "3D" for axis filtering;
# empty means "not resolved yet" - deliberately NOT "3D". A default of 3D filters
# every 2D-only brick out of the catalogue before anything is selected (Motion2D
# would look missing).
# "Node2D", "Node3D", or "Control" for brick compatibility filtering
var selected_object_host_context: String = "Node3D"
var graph_clipboard = GraphClipboard.new(self)
var clipboard_data: Dictionary:
	get:
		return graph_clipboard.clipboard_data
	set(value):
		graph_clipboard.clipboard_data = value
const StateView = preload("res://addons/gdlink/editor/states/state_view.gd")
var state_view = StateView.new()
var _explicit_connection_removals: Dictionary = {} # User-deleted edges, not visibility-filter losses
var last_loaded_object: Node = null
var editor_plugin: EditorPlugin = null
# Track WHICH object is currently loading (prevents save-during-load race condition)
var loading_brick_object: Node = null
var _states_refresh_queued := false  # see _queue_states_refresh
var pending_selected_object: Node = null  # Queue for selection changes while a different object is still loading
var pending_save_after_load: bool = false  # Queue save requests that occur while an object is loading
var _header_update_pending: bool = false  # Guard to prevent multiple deferred header updates from queueing
var fps_display_enabled: bool = false  # FPS counter toggle for running game
# Graph edit commands: the single writer of brick records for edit commands.
const GraphEditCommands = preload("res://addons/gdlink/editor/graph/graph_edit_commands.gd")
const GlobalBricksDialog = preload("res://addons/gdlink/editor/states/global_bricks_dialog.gd")
const GraphHistory = preload("res://addons/gdlink/editor/graph/graph_history.gd")
var history = GraphHistory.new(self)  # undo/redo: edit steps, graph snapshots, applying a snapshot
const GraphLoader = preload("res://addons/gdlink/editor/graph/graph_loader.gd")
var loader = GraphLoader.new(self)  # load, save and flush of the edited graph

## The editor's public load / save / flush calls (the work is in GraphLoader).
func load_bricks() -> void:
	loader.load_bricks()

func save_bricks(force: bool = false) -> void:
	loader.save_bricks(force)

func flush_for_scene_save() -> void:
	loader.flush_for_scene_save()
var edits = GraphEditCommands.new()
var global_bricks = GlobalBricksDialog.new(self)  # the Global choice and Global copies kept in step

## Column / lane layout for the current view mode, deferred (edit commands call it after size changes).
func _relayout_for_view_mode_deferred() -> void:
	if state_view_mode == StateViewMode.SIDE_BY_SIDE:
		state_lanes.call_deferred("_layout_side_by_side")
	else:
		call_deferred("_on_align_columns_pressed")

## Edit-command callbacks for editor-owned state (dirty flag, save-merge removals, selection, column layout).
func _mark_edit_dirty() -> void:
	_node_dirty = true

func _on_edge_connected(from_node: String, from_port: int, to_node: String, to_port: int) -> void:
	_explicit_connection_removals.erase(_connection_key(from_node, from_port, to_node, to_port))

func _on_edge_disconnected(from_node: String, from_port: int, to_node: String, to_port: int) -> void:
	_explicit_connection_removals[_connection_key(from_node, from_port, to_node, to_port)] = true

func _clear_edit_selection(kind: String) -> void:
	if kind == "bricks":
		selected_bricks.clear()
	else:
		selected_frames.clear()

func _on_selection_deleted() -> void:
	state_lanes.call_deferred("_update_state_panel_dots")
	call_deferred("_on_align_columns_pressed")
	state_lanes.call_deferred("_update_graph_frames")

const ContextMenus = preload("res://addons/gdlink/editor/context_menus.gd")
var context_menus = ContextMenus.new()

# Toolbars: main toolbar, add-brick column toolbar, Controls popup. Commands stay in the editor.
const ToolbarView = preload("res://addons/gdlink/editor/toolbar_view.gd")
var toolbar_view = ToolbarView.new()

# Panel placement: bottom panel, side docks, floating window. plugin.gd reaches it as panel.dock.
const DockController = preload("res://addons/gdlink/editor/dock_controller.gd")
var dock = DockController.new()

# Presets toolbar menu: library, folders, save dialog. Inserting stays the editor paste command.
const PresetsMenu = preload("res://addons/gdlink/editor/clipboard/presets_menu.gd")
var presets = PresetsMenu.new()

# State lane presentation: frames, layouts, panel dots. Setup in setup_ui once graph_edit / state_panel exist.
const StateLanesView = preload("res://addons/gdlink/editor/states/state_lanes_view.gd")
var state_lanes = StateLanesView.new()

# Visual Debug presentation: pulses, Flow Sweep, Debug menu. The editor forwards the plugin-facing calls.
const VisualDebugView = preload("res://addons/gdlink/editor/visual_debug_view.gd")
var visual_debug = VisualDebugView.new()

# Where the view looks: remembered per graph, follows added bricks, row close-up on large graphs.
const ViewFocus = preload("res://addons/gdlink/editor/graph/view_focus.gd")
var view_focus = ViewFocus.new()
var visual_debug_enabled: bool:
	get:
		return visual_debug.visual_debug_enabled
	set(value):
		visual_debug.visual_debug_enabled = value
var selected_bricks: Array[BrickNode] = []  # Track selected bricks for future copy functionality
var selected_frames: Array[GraphFrame] = [] # Track selected state frames for whole-state copy
var _is_pasting: bool:
	get:
		return graph_clipboard._is_pasting

var _editing_node: Node = null # The actual node whose logic we are editing (may be child of selected_object)
var _node_dirty: bool = false # Track if current node has unsaved changes
var _clean_states: Dictionary = {} # {node_instance_id: clean_state} - Per-node clean state tracking

# Connection hover tracking (for precise right-click deletion)
const GraphInput = preload("res://addons/gdlink/editor/graph/graph_input.gd")
var input_router = GraphInput.new(self)
var _hovered_connection: Dictionary = {}  # Tracks currently hovered connection for precise deletion

# State metadata (custom state names and colors)
var _state_metadata: Dictionary = {} # {state_idx_str: {color: hex}}

# Safety check for stuck loading states
var loading_start_time: int = 0
const LOADING_TIMEOUT_MSEC = 2000 # 2 seconds timeout for loading state

# Undo/redo state restoration flag (prevents re-entrancy)
var _restoring_state: bool = false  # True when applying undo/redo snapshot

# Undo/Redo drag operation tracking
var _drag_transaction_active: bool = false
var _drag_state_before: Dictionary = {}
var _pre_drag_positions: Dictionary = {}

const PropertyEdits = preload("res://addons/gdlink/editor/graph/property_edits.gd")
var property_edits = PropertyEdits.new(self)

const EditorPalette = preload("res://addons/gdlink/editor/editor_palette.gd")
var palette = EditorPalette.new()

func has_edit_target() -> bool:
	return is_instance_valid(_editing_node)

func clipboard_state(state_index: int) -> Dictionary:
	return {
		"name": state_lanes._get_state_name(state_index),
		"color": state_lanes._get_state_color(state_index).to_html()
	}

func clipboard_variable_node() -> Node:
	if selected_object and is_instance_valid(selected_object):
		return selected_object
	if _editing_node and is_instance_valid(_editing_node):
		return _editing_node
	return null

var columns = EditorLayout.new(self)

# State View Mode (In-Place filtering vs Side-by-Side layout)
enum StateViewMode { IN_PLACE, SIDE_BY_SIDE }
var state_view_mode: StateViewMode = StateViewMode.SIDE_BY_SIDE

# GraphFrame management (state frames)

func _init():
	# Initialize components
	brick_factory = BrickFactory.new()
	connection_manager = ConnectionManager.new()
	persistence_manager = PersistenceManager.new()
	ui_components = UIComponents.new()
	if ClassDB.class_exists("GDLinkEditorMetadata"):
		_native_metadata = ClassDB.instantiate("GDLinkEditorMetadata")
	# Note: undo_managers created per-node in select_object()

func _ready():
	# Set minimum size for bottom panel
	custom_minimum_size = Vector2(0, 400)
	size_flags_vertical = Control.SIZE_EXPAND_FILL
	size_flags_horizontal = Control.SIZE_EXPAND_FILL
	set_anchors_preset(Control.PRESET_FULL_RECT)

	# Pass editor plugin reference to persistence manager
	if editor_plugin:
		persistence_manager.editor_plugin = editor_plugin

		# Connect to editor selection changes
		var editor_selection = editor_plugin.get_editor_interface().get_selection()
		if editor_selection:
			editor_selection.selection_changed.connect(selection_controller._on_editor_selection_changed)

	# Detect the editor's DPI scale.
	_detect_dpi_scale()

	setup_ui()

	# Connect signals
	connection_manager.connection_made.connect(_on_connection_made)
	connection_manager.connection_removed.connect(_on_connection_removed)
	connection_manager.auto_gate_needed.connect(_on_auto_gate_needed)
	brick_factory.brick_created.connect(_on_brick_created)
	brick_factory.brick_resized.connect(_on_brick_resized)
	brick_factory.brick_controls_ready.connect(_on_brick_controls_ready)
	brick_factory.brick_deleted.connect(_on_brick_deleted)
	brick_factory.global_requested.connect(func(brick): global_bricks.open(brick))

	brick_factory.property_changed.connect(_on_property_changed)

	# Note: Undo/redo signals connected per-node when manager is created

	# Keep the UI stacking right on tab switch
	visibility_changed.connect(_on_visibility_changed)

	# Adding bricks needs a node to add them to: grey the add controls out while nothing is selected.
	object_selected.connect(func(_node) -> void: _update_add_controls())
	call_deferred("_update_add_controls")

const NO_SELECTION_HINT := "Select a node in the Scene dock to edit its logic."
const ADD_CONTROL_NAMES := ["AddListenerButton_Column", "AddGateButton_Column", "AddExecutorButton_Column"]

## Enables the add-brick buttons and Presets only while a node is being edited, and shows a hint otherwise.
func _update_add_controls() -> void:
	if not is_instance_valid(graph_edit):
		return
	var editing: bool = _editing_node != null and is_instance_valid(_editing_node)
	var overlay: Node = graph_edit.get_parent()
	var buttons: Array = []
	var add_toolbar: Node = overlay.get_node_or_null("AddBrickToolbar") if overlay else null
	if add_toolbar:
		for button_name in ADD_CONTROL_NAMES:
			buttons.append(add_toolbar.get_node_or_null(button_name))
	var main_toolbar: Node = toolbar_view.toolbar if toolbar_view else null
	if main_toolbar:
		buttons.append(main_toolbar.get_node_or_null("PresetsButton"))
	for button in buttons:
		if button is BaseButton:
			button.disabled = not editing
			button.modulate.a = 1.0 if editing else 0.4
	if overlay:
		var hint: Label = overlay.get_node_or_null("NoSelectionHint")
		if hint == null:
			hint = Label.new()
			hint.name = "NoSelectionHint"
			hint.text = NO_SELECTION_HINT
			hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
			hint.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
			hint.set_anchors_preset(Control.PRESET_FULL_RECT)
			hint.mouse_filter = Control.MOUSE_FILTER_IGNORE
			hint.modulate = Color(1, 1, 1, 0.6)
			overlay.add_child(hint)
		hint.visible = not editing

## Track hovered connection for precise right-click deletion
func _process(_delta: float) -> void:
	if not visible or not graph_edit or not is_visible_in_tree():
		_hovered_connection = {}
		return

	visual_debug.process(_delta)

	# Get mouse position in graph space
	var graph_mouse_pos = _graph_screen_to_content(graph_edit.get_local_mouse_position())

	# Find connection under cursor (uses same threshold as deletion)
	var conn = _find_connection_at_position(graph_mouse_pos)

	# Update tracked hovered connection
	var old_hover = _hovered_connection
	_hovered_connection = conn if conn else {}

	# Hover tracking for precise right-click deletion

# --- Visual Debug entry points (GDLinkDebuggerPlugin, plugin.gd, deferred focus calls) -> VisualDebugView ---

func get_visual_debug_focus_bricks() -> Array:
	return visual_debug.get_visual_debug_focus_bricks()

func _notify_visual_debug_focus_changed() -> void:
	visual_debug._notify_visual_debug_focus_changed()

func notify_debug_session_stopped() -> void:
	visual_debug.notify_debug_session_stopped()

func apply_remote_visual_debug_events(events: Array) -> void:
	visual_debug.apply_remote_visual_debug_events(events)

## Check if keyboard focus is within the GDLink editor panel
func _is_panel_focused() -> bool:
	var focus_owner = get_viewport().gui_get_focus_owner()
	if focus_owner == null:
		return false
	return focus_owner == self or is_ancestor_of(focus_owner)

## Screen pixels at the top and bottom of the graph covered by overlays: the add-brick bar and the logo watermark.
## The view keeps framed bricks clear of them (ViewFocus.overlay_insets).
func _graph_overlay_insets() -> Vector2:
	if not graph_edit or not graph_edit.is_inside_tree():
		return Vector2.ZERO
	var graph_rect := graph_edit.get_global_rect()
	var top := 0.0
	var bottom := 0.0
	var bar := find_child("AddBrickToolbar", true, false) as Control
	if bar and bar.is_visible_in_tree():
		top = clampf(bar.get_global_rect().end.y - graph_rect.position.y, 0.0, graph_rect.size.y * 0.5)
	var mark := find_child("WatermarkContainer", true, false) as Control
	if mark and mark.is_visible_in_tree():
		bottom = clampf(graph_rect.end.y - mark.get_global_rect().position.y, 0.0, graph_rect.size.y * 0.5)
	return Vector2(top, bottom)

func _graph_screen_to_content(screen_position: Vector2) -> Vector2:
	if not graph_edit:
		return screen_position
	# GraphEdit draws a graph point p at p * zoom - scroll_offset.
	var zoom := max(graph_edit.zoom, 0.001)
	return (screen_position + graph_edit.scroll_offset) / zoom

func _input(event: InputEvent) -> void:
	input_router.handle_input(event)

## Ctrl+A: select every brick shown in the graph (the visible State).
func _select_all_visible_bricks() -> void:
	for child in graph_edit.get_children():
		if child is GraphNode and child.is_visible_in_tree():
			child.selected = true

func _duplicate_selected_bricks() -> void:
	await graph_clipboard._duplicate_selected_bricks()

func _detect_dpi_scale():
	palette.detect_dpi_scale(editor_plugin)
	columns.configure(palette.editor_scale, palette.brick_width, palette.column_gap)

	# Pass scale to BrickFactory for internal element scaling
	brick_factory.editor_scale = palette.editor_scale

const EditorSetup = preload("res://addons/gdlink/editor/editor_setup.gd")
const EditorDialogs = preload("res://addons/gdlink/editor/editor_dialogs.gd")
const EditorSelectionController = preload("res://addons/gdlink/editor/editor_selection_controller.gd")
var dialogs = EditorDialogs.new(self)
var selection_controller = EditorSelectionController.new(self)

func setup_ui() -> void:
	EditorSetup.build(self)

# Invoke-GDLinkPlatformPackages.ps1 stamps the version_label.text assignment in this file.
func _make_version_label() -> Label:
	var version_label = Label.new()
	version_label.name = "VersionWatermark"
	var plugin_cfg = ConfigFile.new()
	var cfg_path = "res://addons/gdlink/plugin.cfg"
	var err = plugin_cfg.load(cfg_path)
	var version_text = ""
	if err == OK:
		version_text = plugin_cfg.get_value("plugin", "version", "")
		version_text = RegEx.create_from_string("-rc[0-9]+$").sub(str(version_text), "")  # pre-release stamps are not shown
	version_label.text = ("v" + version_text) if version_text != "" else "GDLink"
	version_label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	version_label.modulate = Color(1, 1, 1, 0.6)
	version_label.add_theme_font_size_override("font_size", 12)
	version_label.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return version_label

func set_plugin_version(plugin_version: String) -> void:
	set_meta("gdlink_plugin_version", plugin_version)
	_refresh_version_watermark()

func _refresh_version_watermark() -> void:
	if not graph_edit:
		return
	var watermark_container := graph_edit.get_node_or_null("WatermarkContainer")
	if not watermark_container:
		return
	var version_label := watermark_container.get_node_or_null("VersionWatermark") as Label
	var plugin_version := str(get_meta("gdlink_plugin_version", ""))
	if plugin_version.is_empty():
		var plugin_cfg := ConfigFile.new()
		if plugin_cfg.load("res://addons/gdlink/plugin.cfg") == OK:
			plugin_version = RegEx.create_from_string("-rc[0-9]+$").sub(str(plugin_cfg.get_value("plugin", "version",
					"unknown")), "")
		else:
			plugin_version = "unknown"
	if version_label:
		version_label.text = "GDLink v%s" % plugin_version
		version_label.modulate = Color(1, 1, 1, 0.6)

func set_selected_object(obj: Node) -> void:
	selection_controller.set_selected_object(obj)

func _connection_key(from_node: Variant, from_port: Variant, to_node: Variant, to_port: Variant) -> String:
	return "%s:%d->%s:%d" % [str(from_node), int(from_port), str(to_node), int(to_port)]

func _on_connection_request(from_node: String, from_port: int, to_node: String, to_port: int):
	# Undo restore replays edges without an edit command (no validation, no undo recording).
	if _restoring_state:
		graph_edit.connect_node(from_node, from_port, to_node, to_port)
		return
	edits.connect_bricks(from_node, from_port, to_node, to_port)

func _on_disconnection_request(from_node: String, from_port: int, to_node: String, to_port: int):
	edits.disconnect_bricks(from_node, from_port, to_node, to_port)

# --- State System Handlers ---

func _on_visible_states_changed(mask: int):
	state_view.show_states(mask)

	# Relayout when state visibility changes, so frames do not overlap
	columns.layout_bricks()

## Tell the user that the graph has bricks this build cannot show (empty list: hide the notice).
func _show_unloaded_notice(unloaded: Array) -> void:
	if not unloaded_notice:
		return
	unloaded_notice.visible = not unloaded.is_empty()
	if unloaded.is_empty():
		unloaded_notice.text = ""
		return
	var types := []
	for b in unloaded:
		if not str(b.type) in types:
			types.append(str(b.type))
	unloaded_notice.text = ("%d brick(s) on this node are not in this GDLink build (%s), so they are not shown. They and "
			+ "their connections are kept and saved unchanged.") % [unloaded.size(), ", ".join(types)]

## Lay out again once the engine's own deferred size updates have run (see _apply_graph_state); saves only if a
## brick moved.
func _relayout_after_deferred_sizes() -> void:
	if not is_inside_tree() or loading_brick_object != null:
		return
	columns.layout_bricks()
	loader.save_bricks()

func _on_initial_state_changed(state_index: int):
	# During load the panel restores the saved value: not an edit (setting metadata would dirty the scene).
	if _restoring_state:
		return
	edits.set_initial_state(state_index)

# --- State View Mode (In-Place vs Side-by-Side) ---

## Connect to Side-by-Side button from StatePanel
func _connect_view_mode_button():
	if state_panel and state_panel.has_meta("view_mode_button"):
		var view_mode_btn = state_panel.get_meta("view_mode_button")
		if view_mode_btn:
			view_mode_btn.toggled.connect(_on_view_mode_toggled)
			# Initialize button state to match default view mode (SIDE_BY_SIDE)
			var should_be_pressed = (state_view_mode == StateViewMode.SIDE_BY_SIDE)
			view_mode_btn.set_pressed_no_signal(should_be_pressed)
			view_mode_btn.text = "Side-by-Side" if should_be_pressed else "Normal"

func _on_view_mode_toggled(pressed: bool):
	if pressed:
		state_view_mode = StateViewMode.SIDE_BY_SIDE
		state_lanes._layout_side_by_side()
	else:
		state_view_mode = StateViewMode.IN_PLACE
		state_lanes._layout_in_place()

func _copy_executor_id_to_clipboard(brick: BrickNode) -> void:
	if not brick or not is_instance_valid(brick):
		return
	var executor_id := str(brick.name)
	if executor_id.is_empty():
		return
	DisplayServer.clipboard_set(executor_id)
	ui_components.notice("Copied executor ID: %s" % executor_id)

func _find_connection_at_position(pos: Vector2) -> Dictionary:
	return ConnectionInput.find_connection(graph_edit, pos)

## Handle node selection - track for copy functionality and refresh frame visuals
func _on_node_selected(node: Node):
	# Update selected arrays by checking what's actually selected in GraphEdit
	# This ensures consistency even if selection changes rapidly
	selected_bricks.clear()
	selected_frames.clear()

	for child in graph_edit.get_children():
		if child is GraphNode and child.selected:
			selected_bricks.append(child)
			if has_method("_update_brick_selection_visuals"):
				call("_update_brick_selection_visuals", child)
		elif child is GraphFrame and child.selected:
			selected_frames.append(child)
	visual_debug.invalidate_flow_sweep()

	# Force refresh frames to show blue selection highlights
	state_lanes._update_graph_frames()

	# Notify inspectors
	emit_signal("object_selected", node)

	# Don't start drag transactions during load/undo/redo
	if _restoring_state:
		return

	# Start drag transaction if not already active
	if not _drag_transaction_active and selected_bricks.size() > 0:
		_drag_transaction_active = true
		_drag_state_before = history._serialize_graph_state()

## Handle node deselection
func _on_node_deselected(node: Node):
	# Update selection arrays
	if node is GraphNode:
		selected_bricks.erase(node)
	elif node is GraphFrame:
		selected_frames.erase(node)
	visual_debug.invalidate_flow_sweep()

	# Force refresh frames
	state_lanes._update_graph_frames()

func _on_delete_nodes_request(_nodes: Array[StringName]):
	# Handle deletion request from GraphEdit (e.g. Delete key)
	edits.delete_selected_bricks()

func _on_connection_made(_from: String, _to: String):
	# Don't save immediately - just mark dirty
	# This handler is redundant with _on_connection_request() but kept for compatibility
	if not _restoring_state:
		_node_dirty = true

func _on_connection_removed(_from: String, _to: String):
	# Don't save immediately - just mark dirty
	# This handler is redundant with _on_disconnection_request() but kept for compatibility
	if not _restoring_state:
		_node_dirty = true

## Auto-insert AND gate between listener and executor (GraphEditCommands).
func _on_auto_gate_needed(from_node: String, to_node: String):
	await edits.insert_auto_gate(from_node, to_node)

## One State and layout pass at the end of the frame, however many bricks were added in it (a paste adds many).
func _queue_states_refresh() -> void:
	if _states_refresh_queued:
		return
	_states_refresh_queued = true
	_refresh_states.call_deferred()

func _refresh_states() -> void:
	_states_refresh_queued = false
	_on_visible_states_changed(state_panel.get_visible_mask())

func _on_brick_created(_brick: BrickNode):
	# A load or undo apply does all of this once, after it has built every brick. Per brick it is a full pass over the
	# graph each time: 225 passes, half a minute, to open a graph of 225 bricks.
	if loading_brick_object != null:
		return
	# Ensure current state visibility applies to the new brick (deferred to prevent port cache errors)
	if state_panel:
		_queue_states_refresh()
		state_lanes._update_state_panel_dots()

	loader.save_bricks()
	loader._ensure_runtime_attached()  # Auto-attach runtime when first brick is created

## Handle brick deletion from X button click (via BrickFactory signal)
func _on_brick_deleted(brick: BrickNode):
	edits.delete_brick_with_undo(brick)

## Called when a brick is minimized/expanded - squish up the column
func _on_brick_resized(_brick: BrickNode):
	# Enforce width (bricks should maintain max width even when collapsed)
	var required_width = _brick.required_width

	# Set width immediately
	_brick.size.x = required_width
	_brick.custom_minimum_size.x = required_width

	# A load or undo apply lays the whole graph out once when it has built every brick; a brick resizing on the way
	# (its rows being built) must not lay out the half-built graph, or save it.
	if loading_brick_object != null:
		return

	# Squish up the entire column after resize (5px GDLink gaps)
	var category = _brick.category
	if category in columns.column_positions:
		columns.reposition(category)  # Squish up this column
		state_lanes._update_graph_frames() # update frames to the new size

	loader.save_bricks()

## Attach editor-side save hooks when collapsed bricks lazily build controls.
func _on_brick_controls_ready(brick: BrickNode):
	_connect_property_signals(brick)

func _on_property_changed(brick: BrickNode) -> void:
	property_edits.property_changed(brick)

func _flush_property_debounce() -> void:
	property_edits.flush()

## Called when user finishes dragging a brick - Snap into new slot order
func _on_brick_drag_end():
	# Find which brick was moved (it should be selected)
	var reordered_categories = {}

	for child in graph_edit.get_children():
		if child is GraphNode and child.selected:
			var category = child.category
			if category != "":
				reordered_categories[category] = true

	# Reposition columns (mode-aware)
	if state_view_mode == StateViewMode.SIDE_BY_SIDE:
		if not reordered_categories.is_empty():
			state_lanes._layout_side_by_side()
	else:
		for category in reordered_categories:
			columns.reposition(category)

	# Save immediately so asterisk appears (standard Godot behavior)
	loader.save_bricks()

	# Record undo for this drag
	if current_undo_manager:
		var state_after = history._serialize_graph_state()

		if _drag_transaction_active:
			# Record the move in undo history
			current_undo_manager.record_change("Move brick(s)", _drag_state_before, state_after)
			# Keep the transaction active for a possible next drag.
			# Use current state as the new before-state so consecutive drags are tracked separately
			_drag_state_before = state_after
			# Keep _drag_transaction_active = true for next drag!
		else:
			# Fallback: Start transaction now if not already active
			# This shouldn't happen often, but handles edge cases
			_drag_transaction_active = true
			_drag_state_before = state_after

## The runtime is the native GDLinkRuntime node (GDLink 2.0); a script on a plain Node is not a runtime.
static func _is_runtime_node(node: Node) -> bool:
	return node != null and node.get_class() == "GDLinkRuntime"

static func _new_runtime_node() -> Node:
	var runtime_node: Node = ClassDB.instantiate("GDLinkRuntime")
	runtime_node.name = "GDLinkRuntime"
	return runtime_node

func _on_copy_pressed(to_system_clipboard := true):
	graph_clipboard._on_copy_pressed(to_system_clipboard)

func _on_paste_pressed():
	await graph_clipboard._on_paste_pressed()

func _paste_clipboard_data(undo_label: String) -> void:
	await graph_clipboard._paste_clipboard_data(undo_label)

signal paste_review_answered(accepted: bool)

## Ask once before a paste or preset that runs project code, calls methods by name or adds global variables.
func confirm_paste(undo_label: String, review: PackedStringArray) -> bool:
	var dialog := ConfirmationDialog.new()
	dialog.title = "%s: please check" % undo_label
	dialog.dialog_text = (("These bricks do more than wire logic:\n\n- %s\n\nOnly insert them if you trust where they "
			+ "came from.")
			% "\n- ".join(review))
	dialog.ok_button_text = undo_label
	dialog.confirmed.connect(func(): paste_review_answered.emit(true))
	dialog.canceled.connect(func(): paste_review_answered.emit(false))
	add_child(dialog)
	dialog.popup_centered()
	var accepted: bool = await paste_review_answered
	dialog.queue_free()
	return accepted

# Preset library (Presets toolbar menu)

func _insert_preset(entry: Dictionary) -> void:
	await graph_clipboard._insert_preset(entry)

## Context-menu entry on a brick, a state frame or the background: save the current
## selection as a preset. A right-clicked brick/frame outside the selection becomes the
## selection first, so 'Add to Presets' always means what was clicked.
func _add_selection_to_presets(clicked: Node) -> void:
	if not _editing_node:
		return
	if clicked and is_instance_valid(clicked) and not clicked.selected:
		for child in graph_edit.get_children():
			if child is GraphNode or child is GraphFrame:
				child.selected = false
		clicked.selected = true
		_on_node_selected(clicked)
	if selected_bricks.is_empty() and selected_frames.is_empty():
		push_warning("Nothing selected to add to presets")
		return
	_on_copy_pressed()
	presets._show_save_preset_dialog(true)

## Manually refresh layout, alignment, and state headers
func _on_refresh_pressed():

	# Reposition all columns
	_on_align_columns_pressed()

	# Refresh state headers based on current mode
	if state_view_mode == StateViewMode.SIDE_BY_SIDE:
		state_lanes._layout_side_by_side()
		# _layout_side_by_side calls _update_graph_frames internally
	else:
		state_lanes._update_graph_frames() # Explicit call for In-Place mode

	# Apply current state visibility (deferred to prevent port cache errors)
	if state_panel:
		call_deferred("_on_visible_states_changed", state_panel.get_visible_mask())

## The editor's one layout pass: State visibility, then lanes (side by side) or columns (in place), then the State
## frames. Brick heights come from reset_size(), which is valid as soon as a brick is built, so no frame has to pass
## first. Lays out only: it does not save or record an undo step.
func _layout_now() -> void:
	for child in graph_edit.get_children():
		if child is GraphNode:
			brick_factory.enforce_brick_width(child)
	if state_panel:
		_on_visible_states_changed(state_panel.get_visible_mask())  # shows/hides by State, then lays out
	else:
		columns.layout_bricks()

## The key a graph's view is remembered under: its scene file and its path in that scene.
func _view_key() -> String:
	var root: Node = _editing_node.owner if _editing_node.owner else _editing_node
	var path := String(root.get_path_to(_editing_node)) if root.is_ancestor_of(_editing_node) else "."
	return "%s::%s" % [root.scene_file_path, path]

func _connect_property_signals(brick: BrickNode) -> void:
	property_edits.connect_signals(brick)

## Re-align columns when tab becomes visible to fix stacking issues
func _on_visibility_changed():
	if visible and is_inside_tree():
		# Sizes only count controls visible in the tree: lay out again now that the tab is shown (no save, no undo
		# step). Deferred: this signal fires before the controls inside the editor are told they are visible, so their
		# sizes are only right once the visibility change has reached them all.
		columns.layout_bricks.call_deferred()

## Align all bricks to their proper column positions (GDLink tight snugging)
func _on_align_columns_pressed():
	# Capture state before alignment
	var state_before = history._serialize_graph_state()

	# Reposition each column
	for category in ["Listener", "Gate", "Executor"]:
		columns.reposition(category)

	# Update frames after alignment to reflect size changes (expand/collapse).
	state_lanes._update_graph_frames()

	var force_save := loading_brick_object == selected_object
	loader.save_bricks(force_save)

	# Record undo change
	if current_undo_manager:
		var state_after = history._serialize_graph_state()
		current_undo_manager.record_change("Align bricks to columns", state_before, state_after)

## Toggle FPS counter display in running game
func _on_fps_toggled(enabled: bool):
	fps_display_enabled = enabled

	# Persist FPS preference on all scene nodes with logic bricks
	var root: Node = null
	if selected_object and selected_object.get_tree():
		root = selected_object.get_tree().edited_scene_root
	elif editor_plugin:
		var iface := editor_plugin.get_editor_interface()
		if iface:
			root = iface.get_edited_scene_root()

	if root:
		var target_nodes: Array = [root]
		target_nodes.append_array(_get_all_children(root))
		for child in target_nodes:
			if child.has_meta("logic_bricks_data"):
				if enabled:
					child.set_meta("gdlink_show_fps", true)
				else:
					# Remove metadata entirely when OFF to avoid polluting .tscn files
					child.remove_meta("gdlink_show_fps")
			var runtime_name = child.get_meta("logic_brick_runtime_name", "GDLinkRuntime")
			var runtime = child.get_node_or_null(NodePath(str(runtime_name)))
			if runtime and runtime.has_method("set_fps_display"):
				runtime.set_fps_display(enabled)
	# Persist project-wide fallback so scenes without metadata still follow the toolbar preference
	var prev_pref := ProjectSettings.get_setting("gdlink/debug/show_fps", false)
	if prev_pref != enabled:
		ProjectSettings.set_setting("gdlink/debug/show_fps", enabled)
		ProjectSettings.save()
	# Mark scene as unsaved so Godot auto-saves before running the game
	if editor_plugin:
		editor_plugin.get_editor_interface().mark_scene_as_unsaved()

## Toggle local variables panel visibility
func _on_vars_pressed():
	if local_vars_panel and is_instance_valid(local_vars_panel):
		local_vars_panel.visible = not local_vars_panel.visible

## Recursively get all children of a node
func _get_all_children(node: Node) -> Array:
	var children = []
	for child in node.get_children():
		children.append(child)
		children.append_array(_get_all_children(child))
	return children

## Update local variables panel with current node's variables
func _update_local_vars_panel():
	if not local_vars_panel or not is_instance_valid(local_vars_panel):
		return

	local_vars_panel.set_current_node(selected_object)

func _mark_scene_as_unsaved() -> void:
	if editor_plugin:
		editor_plugin.get_editor_interface().mark_scene_as_unsaved()

func notify_global_variable_changed(_var_name: String, _value: Variant) -> void:
	brick_factory.clear_variable_picker_cache()
	brick_factory.refresh_variable_pickers(graph_edit)
func notify_global_variable_deleted(_var_name: String) -> void:
	brick_factory.clear_variable_picker_cache()
	brick_factory.refresh_variable_pickers(graph_edit)
func notify_global_variable_renamed(old_name: String, new_name: String, _value: Variant) -> void:
	var r: Dictionary = edits.rename_global_variable(old_name, new_name)

func _unhandled_key_input(event: InputEvent):
	input_router.unhandled_key(event)

# === UNDO/REDO SYSTEM ===

## First defer - schedule second defer to ensure all deferred signals execute first
func _deferred_clear_restoring_state() -> void:
	call_deferred("_clear_restoring_state")

## Clear the restoring state flag (double-deferred to block all deferred signals during load)
func _clear_restoring_state() -> void:
	_restoring_state = false

func _convert_json_types(data: Dictionary) -> Dictionary:
	return graph_clipboard._convert_json_types(data)
