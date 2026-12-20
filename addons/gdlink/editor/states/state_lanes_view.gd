@tool
extends RefCounted

## State lane presentation.
## Owns the per-State frames (build, reuse, colors, cleanup), the side-by-side / in-place layouts, the State panel
## dots and the active-edit-state highlight, and reads State names / colors for display. It never edits graph
## records: State names, colors, the initial State, masks, the edge projection, selection and the saved view mode
## stay with the editor, which this view reaches only through the providers and callbacks given to setup().

const StatePanel = preload("res://addons/gdlink/editor/states/state_panel.gd")
const FRAME_PADDING = 40.0
const FRAME_HEADER_HEIGHT = 40.0
## Distance between state groups in side-by-side mode; a group (3 columns of 520 + 2 gaps of 150) is 1860 wide.
const STATE_GROUP_SPACING = 2000.0

var graph_edit: GraphEdit = null
var state_panel = null
var _graph_frames: Dictionary = {}  # {state_index: GraphFrame}

# Providers (editor-owned state, read only here).
var _editing_node_p: Callable
var _state_metadata_p: Callable
var _selected_frames_p: Callable
var _metrics_p: Callable
# Callbacks into the editor (commands the view may request).
var _refresh_visibility: Callable    # (mask) re-project nodes and edges for the visible States
var _filter_connections: Callable    # () re-project edges only
var _align_columns: Callable         # () column layout without a save
var _frame_input: Callable           # (event, frame) frame click / menu, bound per frame
var _deselect_frame: Callable        # (frame) a removed frame leaves the selection

func setup(p_graph_edit: GraphEdit, p_state_panel, providers: Dictionary, callbacks: Dictionary) -> void:
	graph_edit = p_graph_edit
	state_panel = p_state_panel
	_editing_node_p = providers.editing_node
	_state_metadata_p = providers.state_metadata
	_selected_frames_p = providers.selected_frames
	_metrics_p = providers.metrics
	_refresh_visibility = callbacks.refresh_visibility
	_filter_connections = callbacks.filter_connections
	_align_columns = callbacks.align_columns
	_frame_input = callbacks.frame_input
	_deselect_frame = callbacks.deselect_frame

## Keep the original 140-pixel space between groups even when the editor scales the bricks.
func group_spacing() -> float:
	var widths: Dictionary = _metric("brick_width")
	var occupied: float = widths.Listener + widths.Gate + widths.Executor + 2.0 * _metric("column_gap")
	return maxf(STATE_GROUP_SPACING, occupied + 140.0)

func _editing_node():
	return _editing_node_p.call()

func _state_metadata() -> Dictionary:
	return _state_metadata_p.call()

func _selected_frames() -> Array:
	return _selected_frames_p.call()


func _metric(name: String):
	return _metrics_p.call()[name]

## The frame drawn for a State, if any.
func frames() -> Dictionary:
	return _graph_frames

## A deleted State frame stops being tracked (the editor frees the node).
func forget_frame(state_index: int) -> void:
	_graph_frames.erase(state_index)

## Handler for when the active editing state changes (right-click on state button)
## New bricks will be added to this state.
func _on_active_edit_state_changed(state_index: int):
	# Auto-enable visibility for the active editing state so user can see bricks they're editing
	if state_panel:
		var current_mask = state_panel.get_visible_mask()
		var active_bit = 1 << state_index
		if not (current_mask & active_bit):
			# Add the active state to visible states
			state_panel.visible_mask |= active_bit
			state_panel.update_visuals()
			state_panel.visible_states_changed.emit(state_panel.visible_mask)

	# Update frame colors immediately.
	_update_graph_frames()

func _update_state_panel_dots():
	# Calculate occupied states mask (All bricks that have logic)
	var mask = 0
	var logic_categories = ["Listener", "Gate", "Executor"]
	for child in graph_edit.get_children():
		if child is GraphNode:
			if child.is_queued_for_deletion():
				continue

			var category = child.category
			if category in logic_categories:
				var props = child.properties
				var state = int(props.get("state_mask", 1))
				mask |= state
	state_panel.set_occupied_mask(mask)

## Arrange bricks in horizontal state groups.
func _layout_side_by_side():
	if not state_panel: return

	var visible_mask = state_panel.get_visible_mask()


	# Group bricks by state
	var bricks_by_state: Dictionary = {}

	for child in graph_edit.get_children():
		if child is GraphNode:
			# Skip user-hidden bricks
			if child.user_hidden:
				child.visible = false
				continue

			var category = child.category
			var state_mask = int(child.properties.get("state_mask", 1))
			var state_index = _layout_group_for_mask(state_mask, visible_mask)

			if not bricks_by_state.has(state_index):
				bricks_by_state[state_index] = {"Listener": [], "Gate": [], "Executor": []}

			if category in ["Listener", "Gate", "Executor"]:
				bricks_by_state[state_index][category].append(child)

	# Get all states that have bricks (sorted)
	var all_states = bricks_by_state.keys()
	all_states.sort()

	# Position each state group horizontally - show ALL states with bricks
	var x_offset = 0.0
	for state_index in all_states:
		# Determine if this state should be visible based on state panel
		var is_visible = (visible_mask & (1 << state_index)) != 0
		if visible_mask == 0 and state_index == 0:
			is_visible = true # Default to showing state 1

		var state_data = bricks_by_state[state_index]
		var col_x = x_offset

		for category in ["Listener", "Gate", "Executor"]:
			# Sort bricks by Y position to preserve original order
			var bricks = state_data[category]
			bricks.sort_custom(func(a, b):
				return a.position_offset.y < b.position_offset.y
			)

			var y_pos = 100.0 # room for the frame header
			for brick in bricks:
				# Ensure visibility first so sizing works correctly
				brick.visible = is_visible

				# FIRST: Enforce width constraint on custom_minimum_size
				var required_width = brick.required_width
				if required_width > 0:
					brick.custom_minimum_size.x = required_width

				# Handle expanded/collapsed explicitly for the height:
				# If we rely solely on container visibility, we might get stale sizes if frame hasn't processed
				var is_expanded = brick.expanded
				if is_expanded:
					brick.custom_minimum_size.y = 0 # Auto-height (grow to fit content)
				else:
					# Fixed collapsed height
					brick.custom_minimum_size.y = 48 / (_metric("editor_scale") if "editor_scale" in self else 1.0)

				# SECOND: reset_size() to calculate natural height based on width and active content
				brick.reset_size()

				# THIRD: Ensure size.x is clamped
				if required_width > 0:
					brick.size.x = required_width

				var brick_height = max(brick.size.y, 40.0)

				brick.position_offset = Vector2(col_x, y_pos)
				y_pos += brick_height + _metric("brick_vertical_gap")

			# Advance column X
			col_x += _metric("brick_width")[category] + _metric("column_gap")

		if is_visible:
			x_offset += group_spacing()

	# Force GraphEdit to update connections after repositioning
	# Create or update GraphFrames around state groups.
	_update_graph_frames()

	# The layout above decides visibility by a brick's LOWEST state group, while
	# _refresh_visibility.call() showed it if ANY of its states is visible. A brick shared
	# between states (mask 3 viewed in State 1 alone) is therefore visible when the connection
	# filter ran and hidden now. GraphEdit keeps drawing a connection to a hidden node, and a
	# node hidden since load has no port cache, so the line comes out black, at the node
	# origin, with "Index p_port_idx = 0 is out of bounds" in the log. Re-filter so the
	# connection set matches the visibility the layout just applied; the filter also
	# reconnects every visible connection, which refreshes the curves.
	if graph_edit:
		_filter_connections.call()
		graph_edit.queue_redraw()

## Reset to standard In-Place filtering
func _layout_in_place():
	# First, apply visibility filtering
	var visible_mask = state_panel.get_visible_mask() if state_panel else 1
	_refresh_visibility.call(visible_mask)

	# Then align columns to fix positioning from side-by-side layout
	_align_columns.call()


	# Calculate visible states count for logging
	var visible_count = 0
	for i in range(30):
		if visible_mask & (1 << i):
			visible_count += 1
	if visible_count == 0: visible_count = 1


## Create or update GraphFrames for visible states
func _update_graph_frames():
	if not graph_edit: return

	# Existing frames are reused (not cleared) so their selection survives a refresh.

	# Group bricks by state
	var bricks_by_state = {}
	var node_count = 0
	var all_children = graph_edit.get_children()

	for child in all_children:
		if not child is GraphNode:
			continue

		# Filter specialized nodes (like comments) that aren't logic bricks
		if not child is GraphNode or child.category.is_empty():
			continue

		node_count += 1

		# Metadata extraction aligned with _layout_side_by_side
		var state_mask = int(child.properties.get("state_mask", 1))
		var state = _layout_group_for_mask(state_mask, state_panel.get_visible_mask() if state_panel else 1)

		if not bricks_by_state.has(state):
			bricks_by_state[state] = []
		bricks_by_state[state].append(child)

	# Process visible states
	var visible_mask = state_panel.get_visible_mask() if state_panel else 1
	var active_state_idx = state_panel.active_edit_state if state_panel else 0

	# Calculate bounding boxes for each state
	for state_index in bricks_by_state.keys():
		# Only show frames for visible states (matches buttons selected in panel)
		var is_visible = (visible_mask & (1 << state_index)) != 0
		if visible_mask == 0 and state_index == 0: is_visible = true # Default

		if not is_visible:
			continue

		var bricks = bricks_by_state[state_index]
		if bricks.is_empty():
			continue

		# Calculate bounding box
		var rect = Rect2(bricks[0].position_offset, bricks[0].size)
		for brick in bricks:
			var brick_rect = Rect2(brick.position_offset, brick.size)
			rect = rect.merge(brick_rect)

		# Add padding
		rect = rect.grow(FRAME_PADDING)
		# Adjust for header (always add height even if title is empty)
		rect.position.y -= FRAME_HEADER_HEIGHT
		rect.size.y += FRAME_HEADER_HEIGHT

		# Create/Update Frame
		var frame_name = "StateFrame_%d" % state_index
		var frame: GraphFrame = graph_edit.get_node_or_null(NodePath(frame_name))

		# If frame is queued for deletion, we can't reuse it.
		if is_instance_valid(frame) and frame.is_queued_for_deletion():
			frame = null

		if not is_instance_valid(frame):
			frame = GraphFrame.new()
			frame.name = frame_name
			frame.selectable = true
			frame.draggable = true
			# IGNORE, so clicks fall through to GraphEdit for the manual hit test.
			# If STOP, GraphEdit never sees it, but Frame doesn't handle body clicks well.
			frame.mouse_filter = Control.MOUSE_FILTER_IGNORE
			graph_edit.add_child(frame)
			# Move frame to back so bricks are on top
			graph_edit.move_child(frame, 0)
			frame.set_meta("state_index", state_index)

			# Rename State is available via right-click context menu

		# Disable autoshrink so we can manually size it to our exact calculated bounds
		frame.autoshrink_enabled = false

		# Update title
		var custom_name = _get_state_name(state_index)
		frame.title = custom_name if not custom_name.is_empty() else "State %d" % state_index

		# Position and Size
		frame.position_offset = rect.position
		frame.size = rect.size


		# Frame styling
		var frame_style = StyleBoxFlat.new()

		# 1. Background Color
		# Priority:
		# A. Custom Color (Metadata from Picker)
		# B. State Color (from StatePanel/Theme)
		# C. Default

		var custom_col = Color.TRANSPARENT
		if frame.has_meta("custom_color"):
			custom_col = frame.get_meta("custom_color")
		else:
			custom_col = _get_state_custom_color(state_index)

		var base_bg = Color(0.15, 0.15, 0.15, 0.5)

		if custom_col.a > 0:
			frame_style.bg_color = custom_col
			frame_style.bg_color.a = 0.3 # Transparent tint
		else:
			frame_style.bg_color = base_bg

		# Lighten the background when selected (the border may already be red for the active state)
		if frame.selected:
			frame_style.bg_color = frame_style.bg_color.lightened(0.1)
			frame_style.bg_color.a = min(frame_style.bg_color.a + 0.1, 0.8)

		frame_style.corner_radius_top_left = 4
		frame_style.corner_radius_top_right = 4
		frame_style.corner_radius_bottom_right = 4
		frame_style.corner_radius_bottom_left = 4
		frame_style.border_width_left = 2
		frame_style.border_width_top = 2
		frame_style.border_width_right = 2
		frame_style.border_width_bottom = 2

		# Titlebar Style (Separator Line integrated)
		var title_style = StyleBoxFlat.new()
		title_style.bg_color = frame_style.bg_color.darkened(0.2) # Slightly darker title
		# A custom color gets a darker title.
		if custom_col.a > 0:
			title_style.bg_color = custom_col.darkened(0.4)
			title_style.bg_color.a = 0.6

		title_style.corner_radius_top_left = 4
		title_style.corner_radius_top_right = 4
		title_style.border_width_bottom = 2
		title_style.border_color = Color(1, 1, 1, 0.1) # Subtle divider

		# Titlebar Selected
		var title_style_selected = title_style.duplicate()
		title_style_selected.bg_color = title_style_selected.bg_color.lightened(0.1)

		# 2. Border Color Logic
		# Rule 1: the active edit State always has a red border
		if state_index == active_state_idx:
			frame_style.border_color = Color(1.0, 0.2, 0.2, 1.0) # High-contrast Red
			frame_style.border_width_left = 3
			frame_style.border_width_top = 3
			frame_style.border_width_right = 3
			frame_style.border_width_bottom = 3

			# If also selected, we can't change the border color (must stay red),
			# but we can add a slight background highlight to indicate selection.
			if frame.selected:
				frame_style.bg_color = frame_style.bg_color.lightened(0.2)

		# Rule 2: Selected (but NOT Active) -> Blue Border (Matches StatePanel)
		elif frame.selected:
			frame_style.border_color = Color(0.2, 0.6, 1.0, 1.0) # Bright Blue
			frame_style.border_width_left = 2
			frame_style.border_width_top = 2
			frame_style.border_width_right = 2
			frame_style.border_width_bottom = 2

		# Rule 3: Inactive -> Subtle Grey
		else:
			frame_style.border_color = Color(0.4, 0.4, 0.5, 0.6)

		# Capture clicks on the frame itself, so selecting a frame does not clear the brick selection.
		if not frame.gui_input.is_connected(_frame_input):
			frame.gui_input.connect(_frame_input.bind(frame))

		frame.add_theme_stylebox_override("panel", frame_style)
		# Override panel_selected too, so the custom style survives selection.
		frame.add_theme_stylebox_override("panel_selected", frame_style)

		# Override Titlebars with our separator style
		frame.add_theme_stylebox_override("titlebar", title_style)
		frame.add_theme_stylebox_override("titlebar_selected", title_style_selected)

		frame.tint_color_enabled = false # no frame tint; the stylebox sets the color

		_graph_frames[state_index] = frame

		# Attach the bricks to the frame so they move together.
		for brick in bricks:
			graph_edit.attach_graph_element_to_frame(brick.name, frame.name)

	# CLEANUP: Remove frames for states that are no longer visible or empty
	var valid_indices = {}
	for s_idx in bricks_by_state.keys():
		var is_visible = (visible_mask & (1 << s_idx)) != 0
		if visible_mask == 0 and s_idx == 0: is_visible = true
		if is_visible:
			valid_indices[s_idx] = true

	var cleanup_list = []
	for s_idx in _graph_frames.keys():
		if not valid_indices.has(s_idx):
			cleanup_list.append(s_idx)

	for s_idx in cleanup_list:
		var frame = _graph_frames[s_idx]
		if is_instance_valid(frame):
			# Remove from selection if present
			if frame.selected:
				_deselect_frame.call(frame)
			frame.queue_free()
		_graph_frames.erase(s_idx)

## Remove all tracked graph frames
func _clear_graph_frames():
	# Clean up tracked frames
	for state_idx in _graph_frames.keys():
		var frame = _graph_frames[state_idx]
		if is_instance_valid(frame):
			frame.queue_free()
	_graph_frames.clear()

	# Safety cleanup for any untracked frames
	if is_instance_valid(graph_edit):
		for child in graph_edit.get_children():
			if child is GraphFrame and child.name.begins_with("StateFrame_"):
				child.queue_free()

## Get custom name for a state from metadata
func _get_state_name(state_index: int) -> String:
	if not _editing_node():
		return ""
	var state_names = _editing_node().get_meta("state_names", {})
	return state_names.get(state_index, "")

## Get custom color for a state from metadata
func _get_state_color(state_index: int) -> Color:
	if not _editing_node():
		return Color(0.8, 0.2, 0.2) # Default red

	var state_colors = _editing_node().get_meta("state_colors", {})
	var color_html = state_colors.get(state_index, "")
	if not color_html.is_empty():
		return Color(color_html)

	# Fallback:
	# ONLY use active editing color if it's the current active state
	if state_panel and state_index == state_panel.get_active_edit_state():
		var active_color_html = _editing_node().get_meta("active_state_color", "#FF4C4C")
		return Color(active_color_html)

	# Default neutral blue/gray for unconfigured states
	return Color(0.3, 0.3, 0.4)

func _get_state_custom_color(state_idx: int) -> Color:
	if _state_metadata().has(str(state_idx)):
		var html = _state_metadata()[str(state_idx)].get("color", "")
		if not html.is_empty():
			return Color(html)
	return Color(0,0,0,0) # Invalid/None

## The state group (0-based) a brick is drawn in for side-by-side layout.
## A brick that belongs to several states is drawn in the lowest one that is currently
## visible, so viewing State 1 alone shows a mask-3 brick inside State 1's frame with its
## connections, instead of hiding it in State 0's group. With nothing visible it falls back
## to its lowest state.
func _layout_group_for_mask(state_mask: int, visible_mask: int) -> int:
	var vis_bits := state_mask & visible_mask
	return _get_lowest_bit_index(vis_bits if vis_bits != 0 else state_mask) - 1

## Get 1-indexed position of lowest set bit
func _get_lowest_bit_index(mask: int) -> int:
	for i in range(30):
		if mask & (1 << i):
			return i + 1
	return 1
