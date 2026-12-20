@tool
extends RefCounted

## Per-editor column origins and insertion cursors for in-place and side-by-side views.
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
var _editor

var column_positions: Dictionary = {
	"Listener": Vector2(20, 50),
	"Gate": Vector2(690, 50),     # Placeholder, calculated in configure()
	"Executor": Vector2(1360, 50) # Placeholder, calculated in configure()
}

# Track next Y position per column for auto-stacking (with vertical gap)
var column_next_y: Dictionary = {"Listener": 50, "Gate": 50, "Executor": 50}

func _init(editor) -> void:
	_editor = editor

func configure(editor_scale: float, brick_width: Dictionary, column_gap: float) -> void:
	# Calculate column positions with scaled values
	var margin_x = 20 / editor_scale  # Scale margins normally
	var margin_y = 50 / editor_scale
	column_positions = {
		"Listener": Vector2(margin_x, margin_y),
		"Gate": Vector2(margin_x + brick_width["Listener"] + column_gap, margin_y),
		"Executor": Vector2(margin_x + brick_width["Listener"] + column_gap + brick_width["Gate"] + column_gap, margin_y)
	}

	# Update column_next_y with scaled values
	column_next_y = {
		"Listener": margin_y,
		"Gate": margin_y,
		"Executor": margin_y
	}

func reset_tracking() -> void:
	column_next_y = {"Listener": 50, "Gate": 50, "Executor": 50}

func track_loaded(bricks_to_load: Array, loaded_bricks_by_name: Dictionary) -> void:
	# Update column_next_y tracking to reflect loaded brick positions
	# This ensures new bricks added after loading will be positioned correctly
	for brick_data in bricks_to_load:
		var brick = loaded_bricks_by_name.get(str(brick_data.get("name", "")), null)
		if brick and brick is GraphNode:
			var category = brick.category
			if category in column_next_y:
				var brick_bottom = brick.position_offset.y + brick.size.y + _editor.palette.brick_vertical_gap
				if brick_bottom > column_next_y[category]:
					column_next_y[category] = brick_bottom

## A brick was deleted: an emptied column restarts at its top, and the layout follows the view mode.
func brick_removed(category: String) -> void:
	var has_bricks_in_category = false
	for child in _editor.graph_edit.get_children():
		if child is GraphNode and child.category == category:
			has_bricks_in_category = true
			break
	if not has_bricks_in_category and category in column_next_y:
		column_next_y[category] = column_positions[category].y
	if _editor.state_view_mode == _editor.StateViewMode.SIDE_BY_SIDE:
		_editor.state_lanes.call_deferred("_layout_side_by_side")
	elif category in column_positions:
		call_deferred("reposition", category)

## Place a newly created brick for the current view mode (side-by-side lane column or in-place column tracking),
## size it and relayout. Awaited by GraphEditCommands.create_brick (layout stays with the editor).
func place_new_brick(brick: BrickNode, category: String, active_state: int, state_mask: int) -> void:
	# Set the position immediately, so the brick does not jump
	if _editor.state_view_mode == _editor.StateViewMode.SIDE_BY_SIDE:
		var state_index = active_state
		var col_x = state_index * _editor.state_lanes.group_spacing()

		if category == "Gate": col_x += _editor.palette.brick_width["Listener"] + _editor.palette.column_gap
		elif category == "Executor":
			col_x += (_editor.palette.brick_width["Listener"] + _editor.palette.column_gap
				+ _editor.palette.brick_width["Gate"] + _editor.palette.column_gap)

		var max_y = 100.0
		var last_brick: BrickNode = null

		for child in _editor.graph_edit.get_children():
			if child is GraphNode and child != brick:
				var child_props = child.properties
				var child_category = child.category
				var child_mask = int(child_props.get("state_mask", 1))

				if child_category == category and (child_mask & (1 << state_index)) != 0:
					var child_bottom = child.position_offset.y + child.size.y
					if child_bottom > max_y:
						max_y = child_bottom
						last_brick = child

		var y_pos = max_y + (_editor.palette.brick_vertical_gap if last_brick else 0)
		brick.position_offset = Vector2(col_x, y_pos)
	else:
		# IN_PLACE: Use column tracking
		brick.position_offset = Vector2(column_positions[category].x, column_next_y[category])

	# Force initial width; reset_size() computes the height (valid at once), then the width is clamped again
	_editor.brick_factory.enforce_brick_width(brick)
	brick.reset_size()
	_editor.brick_factory.enforce_brick_width(brick)

	# Position the new brick based on current view mode
	if _editor.state_view_mode == _editor.StateViewMode.SIDE_BY_SIDE:
		# SIDE_BY_SIDE: Calculate exact position based on State and Category
		var state_index = active_state

		var group_x_start = state_index * _editor.state_lanes.group_spacing()

		# Calculate column X within the group
		var col_x = group_x_start
		if category == "Gate":
			col_x += _editor.palette.brick_width["Listener"] + _editor.palette.column_gap
		elif category == "Executor":
			col_x += (_editor.palette.brick_width["Listener"] + _editor.palette.column_gap
				+ _editor.palette.brick_width["Gate"] + _editor.palette.column_gap)

		# Calculate Y position: Find last brick in THIS specific column (State + Category)
		var max_y = 100.0
		var last_brick: BrickNode = null

		for child in _editor.graph_edit.get_children():
			if child is GraphNode and child != brick:
				var child_props = child.properties
				var child_category = child.category
				var child_mask = int(child_props.get("state_mask", 1))

				# Match Category AND State (check if bit is set)
				if child_category == category and (child_mask & state_mask) != 0:
					# Position is only a sanity check; the metadata check above decides.
					var child_bottom = child.position_offset.y + child.size.y
					if child_bottom > max_y:
						max_y = child_bottom
						last_brick = child

		var y_pos = max_y + (_editor.palette.brick_vertical_gap if last_brick else 0)
		brick.position_offset = Vector2(col_x, y_pos)

		# Full relayout, so the new brick lands on the column grid
		_editor.state_lanes._layout_side_by_side()
	else:
		# IN_PLACE: column tracking
		var x_pos = column_positions[category].x
		var y_pos = column_next_y[category]
		brick.position_offset = Vector2(x_pos, y_pos)

		# Update column tracking for next brick (use actual size)
		column_next_y[category] = y_pos + brick.size.y + _editor.palette.brick_vertical_gap

		# Squish up the column to maintain tight spacing
		reposition(category)

		# Update frame bounds to encompass the new brick
		_editor.state_lanes._update_graph_frames()

	_editor.view_focus.show_added([brick])

## Lanes (side by side) or columns (in place), then the State frames, from the bricks' current sizes.
func layout_bricks() -> void:
	if _editor.state_view_mode == _editor.StateViewMode.SIDE_BY_SIDE:
		_editor.state_lanes._layout_side_by_side()  # updates the frames too
	else:
		align_columns_without_save(_editor)
		_editor.state_lanes._update_graph_frames()

## Paste layout (editor): next free Y per column in the target State, before the pasted bricks are placed.
func paste_columns_begin(single_state_mask: int) -> void:
	# Paste is additive; only bricks in the target state count, so pasted bricks can overlap or offset.
	for category in column_next_y.keys():
		var max_y = column_positions[category].y
		for child in _editor.graph_edit.get_children():
			if child is GraphNode:
				var brick_mask = int(child.properties.get("state_mask", 1))
				if child.category == category and (brick_mask & single_state_mask) != 0:
					max_y = max(max_y, child.position_offset.y + child.size.y + _editor.palette.brick_vertical_gap)
		column_next_y[category] = max_y

## Paste layout (editor): position one pasted brick at its column's next free Y (estimated height, no flicker).
func paste_place(brick: BrickNode, brick_data: Dictionary) -> void:
	var category = brick.category
	if category in column_positions and category in column_next_y:
		var x_pos = column_positions[category].x
		var y_pos = column_next_y[category]
		brick.position_offset = Vector2(x_pos, y_pos)
		var estimated_height = 150.0
		if brick_data.has("size") and brick_data["size"] is Vector2:
			estimated_height = max(brick_data["size"].y, 40.0)
		elif brick.expanded == false:
			estimated_height = 48.0 # Collapsed height
		column_next_y[category] += estimated_height + _editor.palette.brick_vertical_gap

func reposition(category: String):
	if _editor.state_view_mode == _editor.StateViewMode.SIDE_BY_SIDE:
		# In Side-by-Side mode, columns interact horizontally, so we must layout everything
		# Using call_deferred to prevent multiple layouts in same frame if called in loop
		_editor.state_lanes.call_deferred("_layout_side_by_side")
	else:
		reposition_column(_editor, category)

## Reposition all columns grouping by state vertically (prevents overlapping frames)
static func reposition_all_columns(editor: Node) -> void:
	# Columns are not repositioned in side-by-side mode.
	if editor.state_view_mode == editor.StateViewMode.SIDE_BY_SIDE:
		return

	# 1. Collect all visible bricks by category AND state
	var bricks_matrix = {} # {state_index: {category: [bricks]}}
	var visible_states = []

	for child in editor.graph_edit.get_children():
		if child is GraphNode and child.visible:
			if child.category.is_empty(): continue

			var category = child.category
			var props = child.properties
			var mask = int(props.get("state_mask", 1))
			var state_index = editor.state_lanes._get_lowest_bit_index(mask) - 1  # lives in StateLanesView

			if not bricks_matrix.has(state_index):
				bricks_matrix[state_index] = {"Listener": [], "Gate": [], "Executor": []}
				visible_states.append(state_index)

			if category in bricks_matrix[state_index]:
				bricks_matrix[state_index][category].append(child)

	visible_states.sort()

	# 2. Starting positions
	var current_state_y = editor.columns.column_positions["Listener"].y
	var categories = ["Listener", "Gate", "Executor"]

	# 3. Position state by state
	for s_idx in visible_states:
		var state_data = bricks_matrix[s_idx]
		var max_y_reached = current_state_y

		for cat in categories:
			var bricks = state_data[cat]
			# Sort by current Y within category
			bricks.sort_custom(func(a, b): return a.position_offset.y < b.position_offset.y)

			var y_cursor = current_state_y
			for brick in bricks:
				brick.reset_size()
				var required_width = brick.required_width
				if required_width > 0:
					brick.custom_minimum_size.x = required_width
					brick.size.x = required_width

				var brick_height = max(brick.size.y, 40.0)
				brick.position_offset = Vector2(editor.columns.column_positions[cat].x, y_cursor)
				y_cursor += brick_height + editor.palette.brick_vertical_gap

			max_y_reached = max(max_y_reached, y_cursor)

		# Move to next state row with a clear gap
		# Logic: Frame extends -80 (top) and +40 (bottom). Total clearance needed > 120.
		# 150 leaves a ~30px visible gap.
		current_state_y = max_y_reached + 150.0

	# Keep the editor's next_y in step
	for cat in categories:
		editor.columns.column_next_y[cat] = current_state_y

## Fallback for single column update (calls full reposition for consistency)
static func reposition_column(editor: Node, _category: String) -> void:
	reposition_all_columns(editor)

## Align all bricks to columns WITHOUT saving (used during load to prevent dirty flag)
static func align_columns_without_save(editor: Node) -> void:
	reposition_all_columns(editor)
