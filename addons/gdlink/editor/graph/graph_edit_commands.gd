@tool
extends RefCounted
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

const SceneVariableRenames = preload("res://addons/gdlink/editor/variables/scene_variable_renames.gd")
var scene_renames = SceneVariableRenames.new()
const UIComponents = preload("res://addons/gdlink/editor/ui_components.gd")

## The editor's graph edit commands, one writer for graph records.
## Each command reads the graph through the providers, writes brick records (metadata) and records exactly one undo
## step through the callbacks given to setup(); it never owns view state (selection, lanes, the hidden-edge cache,
## layout).
## Hide / unhide (user_hidden is a saved brick field). Brick colors, expand / collapse all.
## State names and colors (State metadata on the edited node and the editor State metadata).
## Connect / disconnect, initial State, State mask, delete bricks / frames. Create, auto-gate.
## Paste (payload, State meta, variables, edges) and the clipboard variables it creates.
## Variable renames (open graph, saved metadata, the open scene and the other project scenes).
## Host edits (clear all bricks, rename the runtime node).

var _graph_edit_p: Callable
var _snapshot: Callable           # () -> undo snapshot of the whole graph
var _record_undo: Callable        # (description, state_before) records one undo step if an undo manager is active
var _store_hidden_edges: Callable    # () editor edge projection: disconnect edges of user-hidden bricks into its cache
var _restore_hidden_edges: Callable  # () editor edge projection: reconnect the cached edges
var _refresh_visibility: Callable    # () editor: re-apply State lane visibility (deferred)
var _save: Callable                  # () editor save of the edited graph
var _frames_changed: Callable        # () State lane frames redraw
var _relayout_deferred: Callable     # () column / lane layout for the current view mode, deferred
var _record_undo_delta: Callable  # (description, before, after) undo step with an explicit delta (State rename)
var _mark_dirty: Callable        # () the edited graph has unsaved edits
var _edge_connected: Callable     # (from, from_port, to, to_port) save merge: an edge is no longer an explicit removal
var _edge_disconnected: Callable  # (from, from_port, to, to_port) save merge: remember an explicit removal
var _flow_sweep_changed: Callable # () Flow Sweep design preview is stale
var _clear_selection: Callable    # ("bricks" | "frames") editor selection
var _brick_removed: Callable      # (category) column bookkeeping + relayout after a brick is freed
var _selection_deleted: Callable  # () dots / columns / frames refresh after deleting the selection
var _frame_deleted: Callable      # (state_index) the lane view forgets that State frame
var _dots_changed: Callable       # () State panel dots
var _wire_properties: Callable    # (brick) editor: connect the brick property-control signals (property edits)
var _place_new_brick: Callable    # (brick, category, active_state, state_mask) editor layout of a new brick
var _show_added: Callable         # (bricks) bring pasted bricks into view
var _reposition_column: Callable  # (category) column layout squish
var _paste_columns_begin: Callable  # (single_state_mask) editor paste layout: next free Y per column
var _paste_place: Callable          # (brick, brick_data) editor paste layout: place one pasted brick
var _align_columns: Callable        # () editor column alignment
var _local_variables_changed: Callable  # () editor local variables panel refresh
var _variable_host_p: Callable      # () node that holds the local variables a paste may create
var _mark_scene_unsaved: Callable  # () editor: the edited scene has unsaved changes
var _plugin_p: Callable
var _persistence_p: Callable       # () editor PersistenceManager instance
var _is_runtime_node: Callable     # (node) -> bool: a GDLink runtime node
var _frames_cleared: Callable      # () the lane view drops every State frame
var _frames_refresh: Callable       # () State frames redraw (layout only)
var _connection_manager_p: Callable
var _selected_object_p: Callable
var _editing_node_p: Callable
var _state_metadata_p: Callable
var _factory_p: Callable
var _selected_bricks_p: Callable
var _selected_frames_p: Callable
var _state_panel_p: Callable

func setup(providers: Dictionary, callbacks: Dictionary) -> void:
	_graph_edit_p = providers.graph_edit
	_snapshot = callbacks.snapshot
	_record_undo = callbacks.record_undo
	_store_hidden_edges = callbacks.store_hidden_edges
	_restore_hidden_edges = callbacks.restore_hidden_edges
	_refresh_visibility = callbacks.refresh_visibility
	_save = callbacks.save
	_frames_changed = callbacks.frames_changed
	_relayout_deferred = callbacks.relayout_deferred
	_record_undo_delta = callbacks.record_undo_delta
	_mark_dirty = callbacks.mark_dirty
	_edge_connected = callbacks.edge_connected
	_edge_disconnected = callbacks.edge_disconnected
	_flow_sweep_changed = callbacks.flow_sweep_changed
	_clear_selection = callbacks.clear_selection
	_brick_removed = callbacks.brick_removed
	_selection_deleted = callbacks.selection_deleted
	_frame_deleted = callbacks.frame_deleted
	_dots_changed = callbacks.dots_changed
	_wire_properties = callbacks.wire_properties
	_place_new_brick = callbacks.place_new_brick
	_show_added = callbacks.get("show_added", func(_bricks: Array): pass)
	_reposition_column = callbacks.reposition_column
	_paste_columns_begin = callbacks.paste_columns_begin
	_paste_place = callbacks.paste_place
	_align_columns = callbacks.align_columns
	_local_variables_changed = callbacks.local_variables_changed
	_variable_host_p = providers.variable_host
	_mark_scene_unsaved = callbacks.mark_scene_unsaved
	_plugin_p = providers.plugin
	_persistence_p = providers.persistence
	_is_runtime_node = callbacks.is_runtime_node
	_frames_cleared = callbacks.frames_cleared
	_frames_refresh = callbacks.frames_refresh
	_connection_manager_p = providers.connection_manager
	_selected_object_p = providers.selected_object
	_editing_node_p = providers.editing_node
	_state_metadata_p = providers.state_metadata
	_factory_p = providers.brick_factory
	_selected_bricks_p = providers.selected_bricks
	_selected_frames_p = providers.selected_frames
	_state_panel_p = providers.state_panel

func _graph_edit() -> GraphEdit:
	return _graph_edit_p.call()

func _factory():
	return _factory_p.call()

func _selected_bricks() -> Array:
	return _selected_bricks_p.call()

func _selected_frames() -> Array:
	return _selected_frames_p.call()

func _state_panel():
	return _state_panel_p.call()

func _editing_node():
	return _editing_node_p.call()

func _plugin():
	return _plugin_p.call()

func _connection_manager():
	return _connection_manager_p.call()

func _selected_object():
	return _selected_object_p.call()

func _state_metadata() -> Dictionary:
	return _state_metadata_p.call()

# ---- hide / unhide ---------------------------------------------------------------------------------------------------

## Return the number of user-hidden bricks
func hidden_brick_count() -> int:
	var count = 0
	if _graph_edit():
		for child in _graph_edit().get_children():
			if child is GraphNode and child.user_hidden:
				count += 1
	return count

## H: Hide currently selected bricks AND their direct connections
func hide_selected_bricks():
	# Capture state before hiding
	var state_before = _snapshot.call()

	var nodes_to_hide: Array[BrickNode] = []

	# Collect selected nodes first
	for child in _graph_edit().get_children():
		if child is GraphNode and child.selected:
			nodes_to_hide.append(child)

	# Also collect directly connected nodes
	var connected_nodes: Array[BrickNode] = []
	for node in nodes_to_hide:
		for conn in _graph_edit().get_connection_list():
			if conn.from_node == node.name:
				var to_node = _graph_edit().get_node_or_null(NodePath(conn.to_node))
				if to_node is GraphNode and to_node not in nodes_to_hide:
					connected_nodes.append(to_node)
			if conn.to_node == node.name:
				var from_node = _graph_edit().get_node_or_null(NodePath(conn.from_node))
				if from_node is GraphNode and from_node not in nodes_to_hide:
					connected_nodes.append(from_node)

	# Merge lists
	for n in connected_nodes:
		if n not in nodes_to_hide:
			nodes_to_hide.append(n)

	# Hide all and store connections
	var count = 0
	for node in nodes_to_hide:
		node.user_hidden = true
		node.visible = false
		count += 1

	# Disconnect and store connections involving hidden nodes
	_store_hidden_edges.call()

	# Record undo change
	_record_undo.call("Hide selected bricks", state_before)


## Alt+H: Unhide all user-hidden bricks and restore connections
func unhide_all_bricks():
	# Capture state before unhiding
	var state_before = _snapshot.call()

	var count = 0
	for child in _graph_edit().get_children():
		if child is GraphNode and child.user_hidden:
			child.user_hidden = false
			child.visible = true
			count += 1

	# Restore hidden connections
	_restore_hidden_edges.call()

	# Record undo change
	_record_undo.call("Unhide all bricks", state_before)

	# Reapply state visibility (deferred to prevent port cache errors)
	_refresh_visibility.call()

## Ctrl+H: Hide all bricks that are NOT selected + their connections
func hide_unselected_bricks():
	# Capture state before hiding
	var state_before = _snapshot.call()

	var count = 0
	for child in _graph_edit().get_children():
		if child is GraphNode and not child.selected:
			child.user_hidden = true
			child.visible = false
			count += 1

	_store_hidden_edges.call()

	# Record undo change
	_record_undo.call("Hide unselected bricks", state_before)


# ---- brick appearance ----------------------------------------------------------------------------------------------

## Apply color to selected Bricks and Frames
func apply_color_to_selection(color: Color):
	var changed = false
	var state_before = _snapshot.call()

	# Apply to selected bricks
	for brick in _selected_bricks():
		if is_instance_valid(brick):
			set_brick_color(brick, color)
			changed = true

	# Apply to selected frames
	for frame in _selected_frames():
		if is_instance_valid(frame):
			var state_idx = frame.get_meta("state_index", -1)
			if state_idx >= 0 and _state_panel():
				set_state_custom_color(state_idx, color)
				changed = true

	if changed:
		# Refresh visuals
		_frames_changed.call()
		_save.call()

		# Record undo
		_record_undo.call("Apply Color", state_before)

func set_brick_color(brick: BrickNode, color: Color):
	brick.brick_color = color

	# Apply visually to both normal and selected states
	var style_panel = brick.get_theme_stylebox("panel").duplicate()
	if style_panel is StyleBoxFlat:
		style_panel.border_color = color
		style_panel.bg_color = Color("#1E1E1E").blend(color * 0.15)
		brick.add_theme_stylebox_override("panel", style_panel)

	var style_panel_sel = brick.get_theme_stylebox("panel_selected").duplicate()
	if style_panel_sel is StyleBoxFlat:
		style_panel_sel.border_color = color
		style_panel_sel.bg_color = Color("#1E1E1E").blend(color * 0.2)
		brick.add_theme_stylebox_override("panel_selected", style_panel_sel)

	var style_title = brick.get_theme_stylebox("titlebar").duplicate()
	if style_title is StyleBoxFlat:
		style_title.bg_color = color.darkened(0.6)
		style_title.border_color = color
		brick.add_theme_stylebox_override("titlebar", style_title)

	var style_title_sel = brick.get_theme_stylebox("titlebar_selected").duplicate()
	if style_title_sel is StyleBoxFlat:
		style_title_sel.bg_color = color.darkened(0.5)
		style_title_sel.border_color = color
		brick.add_theme_stylebox_override("titlebar_selected", style_title_sel)

	_save.call()

## Toggle expanded state for VISIBLE bricks only (current state)
func toggle_expand_all(expanded: bool):
	# Capture state before toggling
	var state_before = _snapshot.call()

	for child in _graph_edit().get_children():
		if child is GraphNode:
			# Only toggle VISIBLE bricks - skip hidden bricks from other states
			if not child.visible:
				continue

			# Skip Group nodes or nodes without buttons
			var minimize_btn = _find_minimize_button(child)
			var content = child.get_node_or_null("ContentContainer")

			if minimize_btn and content:
				# Force state
				if expanded:
					_factory()._ensure_brick_controls_ready(child, content)
				content.visible = expanded
				child.expanded = expanded
				minimize_btn.text = "-" if expanded else "+"

				# Sync header visibility, so the Name field hides on bulk collapse too.
				var header_container = child.get_node_or_null("HeaderContainer")
				if not header_container: # Fallback lookup
					for n in child.get_children():
						if n.name == "HeaderContainer":
							header_container = n
							break

				if header_container:
					var header_content = header_container.get_node_or_null("HeaderContent")
					if header_content:
						header_content.visible = expanded

				# Adjust size
				if expanded:
					child.custom_minimum_size.y = 0  # Reset minimum height for expansion
					var saved_size = child.saved_size
					child.size = saved_size
					# Force reset size to auto-calculate
					child.reset_size()
					if child is GraphNode:
						_factory().enforce_brick_width(child)
				else:
					child.saved_size = child.size
					child.custom_minimum_size.y = 40  # Force constrain height
					child.size.y = 40  # Compact height

				# Enforce category width in both expanded and collapsed states
				_factory().enforce_brick_width(child)

	# Re-align columns to fix gaps (use appropriate layout for current mode)
	_relayout_deferred.call()

	# Record undo change
	_record_undo.call("Expand all bricks" if expanded else "Collapse all bricks", state_before)

func _find_minimize_button(brick: BrickNode) -> Button:
	# Try titlebar
	if brick.has_method("get_titlebar_hbox"):
		var hbox = brick.get_titlebar_hbox()
		if hbox:
			var container = hbox.get_node_or_null("BrickButtons")
			if container:
				# Try the direct path first
				var btn = container.get_node_or_null("MinimizeButton")
				if btn: return btn
				# Then inside the wrapper container
				for child in container.get_children():
					if child is Container:  # MarginContainer, CenterContainer, etc.
						var wrapped_btn = child.get_node_or_null("MinimizeButton")
						if wrapped_btn: return wrapped_btn

	# Try direct child container
	var container = brick.get_node_or_null("BrickButtons")
	if container:
		# Try direct
		var btn = container.get_node_or_null("MinimizeButton")
		if btn: return btn
		# Try in wrapper
		for child in container.get_children():
			if child is Container:  # MarginContainer, CenterContainer, etc.
				var wrapped_btn = child.get_node_or_null("MinimizeButton")
				if wrapped_btn: return wrapped_btn

	return null

# ---- State names and colors ------------------------------------------------------------------------------------------

## Set custom name for a state in metadata
func set_state_name(state_index: int, name: String, record_undo: bool = true):
	if not _editing_node(): return

	var state_names = _editing_node().get_meta("state_names", {})
	var old_name = state_names.get(state_index, "")

	if name.is_empty():
		state_names.erase(state_index)
	else:
		state_names[state_index] = name

	_editing_node().set_meta("state_names", state_names)
	if _state_panel():
		_state_panel().set_state_name(state_index, name)
	if _graph_edit() and _factory():
		for child in _graph_edit().get_children():
			if child is GraphNode:
				var content = child.get_node_or_null("ContentContainer")
				if content:
					_factory().controls.refresh_state_option_controls(content)

	if record_undo and old_name != name:
		_record_undo_delta.call(
			"Rename State %d" % state_index,
			{"_state_names": {state_index: old_name}},
			{"_state_names": {state_index: name}}
		)

	# Refresh frames to show new name (deferred)
	_frames_changed.call_deferred()

## Set custom color for a state in metadata
func set_state_color(state_index: int, color: Color, persist_now: bool = true):
	if not _editing_node(): return

	var state_colors = _editing_node().get_meta("state_colors", {})
	state_colors[state_index] = color.to_html()
	_editing_node().set_meta("state_colors", state_colors)

	# If this is the active state, also update the global active color for consistency
	if _state_panel() and state_index == _state_panel().get_active_edit_state():
		_editing_node().set_meta("active_state_color", color.to_html())
		_state_panel().update_editing_color(color)

	if persist_now:
		_save.call()
		_frames_changed.call_deferred()

func set_state_custom_color(state_idx: int, color: Color):
	# Persist custom color metadata for undo/clipboard flows
	if not _state_metadata().has(str(state_idx)):
		_state_metadata()[str(state_idx)] = {}
	_state_metadata()[str(state_idx)]["color"] = color.to_html()
	set_state_color(state_idx, color, false)

# ---- structure: connections, initial State, State mask, delete -----------------------------------------------------
# The editor keeps the undo-restore guard on its GraphEdit signal handlers, so replaying an undo state never re-enters
# these commands (rehydration must not re-emit edit commands).

## Connect two bricks (GraphEdit connection_request outside an undo restore).
func connect_bricks(from_node: String, from_port: int, to_node: String, to_port: int) -> void:
	_mark_dirty.call()
	if _connection_manager().validate_connection(from_node, from_port, to_node, to_port, _graph_edit()):
		var state_before = _snapshot.call()
		_graph_edit().connect_node(from_node, from_port, to_node, to_port)
		_edge_connected.call(from_node, from_port, to_node, to_port)
		_flow_sweep_changed.call()
		# Not saved here: the edit is marked dirty and saved on node switch / scene save.
		_record_undo.call("Connect %s → %s" % [from_node, to_node], state_before)

## Disconnect two bricks; the editor remembers the explicit removal so the save merge does not carry it forward.
func disconnect_bricks(from_node: String, from_port: int, to_node: String, to_port: int) -> void:
	_mark_dirty.call()
	var state_before = _snapshot.call()
	_graph_edit().disconnect_node(from_node, from_port, to_node, to_port)
	_edge_disconnected.call(from_node, from_port, to_node, to_port)
	_flow_sweep_changed.call()
	_record_undo.call("Disconnect %s → %s" % [from_node, to_node], state_before)

## The initial State of the selected host (node metadata, not brick data): one delta undo step when it changes.
func set_initial_state(state_index: int) -> void:
	var host = _selected_object()
	if host:
		var old_initial_state = host.get_meta("initial_state", 0)
		host.set_meta("initial_state", state_index)
		_mark_dirty.call()
		if old_initial_state != state_index:
			_record_undo_delta.call(
				"Set initial state to %d" % (state_index + 1),
				{"_initial_state": old_initial_state},
				{"_initial_state": state_index}
			)

## Assign / Add / Remove the active edit State on the selected bricks (native mask transform).
func modify_selected_bricks_state(operation: String) -> void:
	var state_before = _snapshot.call()
	var panel = _state_panel()
	var state_idx: int = clampi(panel.get_active_edit_state() if panel else 0, 0, 29)
	var selected := []
	var by_name := {}
	for child in _graph_edit().get_children():
		if child is GraphNode and child.selected:
			selected.append({"name": child.name, "mask": child.properties.get("state_mask", 1)})
			by_name[String(child.name)] = child
	var result: Dictionary = GDLinkEditorGraph.apply_state_mask(selected, operation, state_idx)
	for cleared in result.cleared:
		if by_name[String(cleared)].global_group.is_empty():
			push_warning("Brick state mask cleared to 0. Defaulting to State 1.")
	for change in result.changes:
		var node: BrickNode = by_name[String(change.name)]
		var props = node.properties
		# A Global copy removed from its only State: mask 0 tells the Global follow-up (record_undo) to take its group
		# out of that State, instead of moving the copy to State 0.
		var cleared_here: bool = String(change.name) in result.cleared.map(func(c): return String(c))
		props["state_mask"] = 0 if cleared_here and not node.global_group.is_empty() else change.mask
		node.properties = props
	if int(result.count) > 0:
		_record_undo.call(result.description, state_before)
		_save.call()
		_dots_changed.call()
		# If we removed from current view, they might vanish: re-apply lane visibility (deferred).
		_refresh_visibility.call()

## Delete one brick with its own undo step (a brick close button).
func delete_brick_with_undo(brick: BrickNode) -> void:
	if not is_instance_valid(brick):
		return
	var brick_name = brick.brick_name
	var state_before = _snapshot.call()
	delete_brick(brick)
	_record_undo.call("Delete %s" % brick_name, state_before)

## Delete one brick and its edges. The caller records undo.
func delete_brick(brick: BrickNode) -> void:
	_mark_dirty.call()
	for conn in _graph_edit().get_connection_list():
		if conn.from_node == brick.name or conn.to_node == brick.name:
			_graph_edit().disconnect_node(conn.from_node, conn.from_port, conn.to_node, conn.to_port)
	var category = brick.category
	brick.free()
	_brick_removed.call(category)

## Delete the selected bricks and State frames (one undo step).
func delete_selected_bricks() -> void:
	var count = 0
	var state_before = _snapshot.call()
	var bricks_to_delete = _selected_bricks().duplicate()
	var frames_to_delete = _selected_frames().duplicate()
	for brick in bricks_to_delete:
		if is_instance_valid(brick):
			_graph_edit().remove_child(brick)
			brick.queue_free()
			count += 1
	_clear_selection.call("bricks")
	for frame in frames_to_delete:
		if is_instance_valid(frame):
			if frame.has_meta("state_index"):
				# Clear the State custom name when its frame is deleted.
				set_state_name(frame.get_meta("state_index"), "")
			_graph_edit().remove_child(frame)
			frame.queue_free()
			count += 1
	_clear_selection.call("frames")
	if count > 0:
		_save.call()
		_record_undo.call("Delete Selection", state_before)
		_selection_deleted.call()

## Delete the selected State frames: their States leave every brick mask, and a brick left in no State is deleted.
func delete_selected_frames() -> void:
	if _selected_frames().is_empty():
		return
	var state_before = _snapshot.call()
	var states_to_remove = []
	for frame in _selected_frames():
		if is_instance_valid(frame):
			var state_idx = frame.get_meta("state_index", -1)
			if state_idx != -1:
				states_to_remove.append(state_idx)
				_frame_deleted.call(state_idx)
			_graph_edit().remove_child(frame)
			frame.queue_free()
	_clear_selection.call("frames")
	if not states_to_remove.is_empty():
		for child in _graph_edit().get_children():
			if child is GraphNode:
				var props = child.properties
				var mask = int(props.get("state_mask", 1))
				var original_mask = mask
				for state_idx in states_to_remove:
					mask &= ~(1 << state_idx)
				if mask == 0:
					# Orphaned (in no State): deleted.
					_graph_edit().remove_child(child)
					child.queue_free()
				elif mask != original_mask:
					props["state_mask"] = mask
					child.properties = props
					if _state_panel():
						_dots_changed.call()
	if _state_panel():
		_dots_changed.call()
	_record_undo.call("Delete Frames", state_before)
	_save.call()

# ---- create --------------------------------------------------------------------------------------------------------

## Create a brick of a type in the active edit State (Add-brick menu).
func create_brick(category: String, brick_type: String) -> void:
	var target = _editing_node()
	if not target:
		return  # nothing is being edited: a brick here would have no graph to save into
	var state_before = _snapshot.call()
	var brick_data = {
		"category": category,
		"brick_type": brick_type,
		"position": Vector2.ZERO,  # set by the placement
		"properties": {}
	}
	# Assign the brick to the ACTIVE EDITING state (right-click selected state).
	var panel = _state_panel()
	var active_state = panel.get_active_edit_state() if panel else 0
	var state_mask = 1 << active_state
	brick_data["properties"]["state_mask"] = state_mask
	var brick = _factory().create_brick(brick_data, _graph_edit())
	if brick:
		_wire_properties.call(brick)
		_place_new_brick.call(brick, category, active_state, state_mask)
		# Not saved here: marked dirty, saved on node switch / scene save (keeps undo able to clear dirty).
		_mark_dirty.call()
		_record_undo.call("Create %s %s" % [category, brick_type], state_before)

## Create a new brick at specific position (Shift+A menu)
func create_brick_at(category: String, position: Vector2) -> void:
	if not _editing_node():
		return  # nothing is being edited: a brick here would have no graph to save into
	# Capture state before creation
	var state_before = _snapshot.call()

	var brick_type = "Always"
	if category == "Gate":
		brick_type = "AND"
	elif category == "Executor":
		var host = _selected_object()
		if host is Node3D:
			brick_type = "Motion3D"
		elif host is Node2D:
			brick_type = "Motion2D"
		else:
			brick_type = "PRINT"

	var brick_data = {
		"category": category,
		"brick_type": brick_type,
		"position": position,
		"properties": {}
	}

	# Set active state mask
	var active_state = _state_panel().get_active_edit_state() if _state_panel() else 0
	var state_mask = (1 << active_state)
	brick_data["properties"]["state_mask"] = state_mask

	if category == "Gate":
		brick_data["properties"]["gate_type"] = "AND"

	var brick = _factory().create_brick(brick_data, _graph_edit())
	if brick:

		_wire_properties.call(brick)

		# Record creation in undo history (using full state diff)
		_record_undo.call("Add %s Brick" % category, state_before)

		_save.call()



## Auto-insert AND gate between listener and executor
func insert_auto_gate(from_node: String, to_node: String) -> void:
	# Capture state before auto-insertion
	var state_before = _snapshot.call()

	var from_brick = _graph_edit().get_node_or_null(from_node)
	var to_brick = _graph_edit().get_node_or_null(to_node)

	if not from_brick or not to_brick:
		return

	# Calculate midpoint position
	var from_pos = from_brick.position_offset
	var to_pos = to_brick.position_offset
	var mid_pos = Vector2(
		(from_pos.x + to_pos.x) / 2,
		(from_pos.y + to_pos.y) / 2
	)

	# Inherit state mask from the listener (from_brick) so the gate stays in the same state layer
	var listener_props = from_brick.properties
	var inherited_mask = int(listener_props.get("state_mask", 1))

	# Create AND gate brick
	var gate_data = {
		"category": "Gate",
		"type": "Gate",
		"brick_type": "AND",
		"position": mid_pos,
		"enabled": true,
		"properties": {
			"gate_type": "AND",
			"state_mask": inherited_mask
		}
	}

	var gate = _factory().create_brick(gate_data, _graph_edit())
	if gate:

		_wire_properties.call(gate)

		# Connect: Listener -> Gate
		_graph_edit().connect_node(from_node, 0, gate.name, 0)
		# Connect: Gate -> Executor
		_graph_edit().connect_node(gate.name, 0, to_node, 0)

		gate.category = "Gate" # Explicitly ensure category is set for reordering
		gate.reset_size()  # the height is valid at once: no frame has to pass
		_factory().enforce_brick_width(gate)

		# Squish the gate column to close any gaps
		_reposition_column.call("Gate")
		_save.call()

		# Record undo change
		_record_undo.call("Auto-insert AND gate", state_before)

# ---- paste and clipboard variables -----------------------------------------------------------------------------------

## A paste: the payload's bricks into the active edit State with fresh ids, its State name / color and its
## variables, remapped edges, one save and one undo step. The payload is not modified (pasting again works). It runs
## to the end without waiting a frame, so it always finishes on the graph it started on. The State name it sets is
## part of the same undo step.
func paste_payload(payload: Dictionary, undo_label: String) -> void:
	var state_before = _snapshot.call()
	var name_before := {}
	var name_after := {}

	# Get active editing state to assign to pasted bricks (right-click selected state)
	var panel = _state_panel()
	var active_state: int = clampi(panel.get_active_edit_state() if panel else 0, 0, 29)
	var single_state_mask = 1 << active_state  # Convert index to bitmask

	_paste_columns_begin.call(single_state_mask)

	# Native paste plan: copies masked to the active State, explicit unique ids, remapped edges. payload is
	# not modified, so the same payload can be pasted again (into another State) unchanged.
	var existing_names := []
	for child in _graph_edit().get_children():
		existing_names.append(String(child.name))
	var taken := {}
	for n in existing_names:
		taken[n] = true
	var new_ids := []
	for _i in payload.get("bricks", []).size():
		var candidate := "brick_%d" % randi()
		while taken.has(candidate):
			candidate = "brick_%d" % randi()
		taken[candidate] = true
		new_ids.append(candidate)
	var plan: Dictionary = GDLinkEditorGraph.plan_paste(payload, new_ids, active_state, existing_names)

	# Apply state metadata (name/color) if the clipboard has it.
	var meta: Dictionary = plan.state_meta
	if not meta.is_empty():
		if panel:
			var new_name = meta.get("name", "")
			if not new_name.is_empty():
				name_before[active_state] = _editing_node().get_meta("state_names", {}).get(active_state, "")
				name_after[active_state] = new_name
				set_state_name(active_state, new_name, false)  # recorded below with the paste
			var new_color_html = meta.get("color", "")
			if not new_color_html.is_empty():
				panel.update_editing_color(Color(new_color_html))

	apply_clipboard_variables(payload.get("variables", {}))

	# Paste bricks (with new IDs)
	var bricks_to_paste: Array = plan.bricks
	var pasted := []
	for i in bricks_to_paste.size():
		var brick_data: Dictionary = bricks_to_paste[i]
		brick_data.erase("global")  # a pasted brick is a new, local brick, never a copy of a Global group
		var brick = _factory().create_brick(brick_data, _graph_edit())
		if brick == null:
			continue
		brick.name = new_ids[i]

		_wire_properties.call(brick)

		_paste_place.call(brick, brick_data)
		pasted.append(brick)

	# Restore connections with remapped IDs
	for e in plan.connections:
		# A brick the factory refused is not in the graph: skip its edges.
		if _graph_edit().get_node_or_null(NodePath(e.from_node)) and _graph_edit().get_node_or_null(NodePath(e.to_node)):
			_graph_edit().connect_node(e.from_node, e.from_port, e.to_node, e.to_port)

	# Auto-align (layout only; the single save and undo step follow)
	if payload.get("bricks", []).size() > 0:
		_align_columns.call()
		_frames_refresh.call()
		_show_added.call(pasted)

	_save.call()
	# One undo step for the whole paste, including the State name it set.
	var state_after = _snapshot.call()
	if not name_before.is_empty():
		state_before["_state_names"] = name_before
		state_after["_state_names"] = name_after
	_record_undo_delta.call("%s %d bricks" % [undo_label, payload.get("bricks", []).size()], state_before, state_after)

func apply_clipboard_variables(payload: Dictionary) -> void:
	if payload.is_empty():
		return
	var local_node: Node = _variable_host_p.call()
	var local_vars: Dictionary = local_node.get_meta("local_variables", {}) if local_node else {}
	var global_vars = ProjectSettings.get_setting("gdlink/global_variables", {})
	if not (global_vars is Dictionary):
		global_vars = {}
	# Which variables the paste creates (existing names are kept): native plan; the stores are written here.
	var plan: Dictionary = GDLinkEditorGraph.plan_clipboard_variables(payload, local_vars, global_vars)
	var created_local := 0
	var created_global := 0
	if local_node and payload.get("local", {}) is Dictionary:
		var local_types: Dictionary = local_node.get_meta("local_var_types", {})
		var local_constraints: Dictionary = local_node.get_meta("local_var_constraints", {})
		var local_debug: Dictionary = local_node.get_meta("local_var_debug", {})
		for var_name in plan.local:
			var entry: Dictionary = plan.local[var_name]
			local_vars[var_name] = entry.get("value")
			if entry.has("type"):
				local_types[var_name] = entry.type
			if entry.has("constraints"):
				local_constraints[var_name] = entry.constraints
			if entry.has("debug"):
				local_debug[var_name] = true
			created_local += 1
		local_node.set_meta("local_variables", local_vars)
		local_node.set_meta("local_var_types", local_types)
		local_node.set_meta("local_var_constraints", local_constraints)
		local_node.set_meta("local_var_debug", local_debug)
	if payload.get("global", {}) is Dictionary:
		for var_name in plan.global:
			global_vars[var_name] = plan.global[var_name]
			created_global += 1
		if created_global > 0:
			ProjectSettings.set_setting("gdlink/global_variables", global_vars)
			ProjectSettings.save()
	if created_local > 0:
		_local_variables_changed.call()
	if created_local > 0 or created_global > 0:
		if _factory():
			_factory().clear_variable_picker_cache()

# ---- variable renames ----------------------------------------------------------------------------------------------

## Rename a local variable: references on the open graph, then pickers, save and the scene dirty flag. One
## transaction for the variables panel (it does not record undo).
func rename_local_variable(old_name: String, new_name: String) -> int:
	var updated := rename_variable_references_in_open_graph("Local", old_name, new_name)
	_factory().clear_variable_picker_cache()
	_factory().refresh_variable_pickers(_graph_edit())
	_save.call()
	_mark_scene_unsaved.call()
	return updated

## Rename a global variable everywhere: the open graph, other GraphNodes' metadata in the open scene, and the other
## project scenes on disk (file I/O reports counts), then pickers, save and the scene dirty flag.
func rename_global_variable(old_name: String, new_name: String) -> Dictionary:
	var open_graph := rename_variable_references_in_open_graph("Global", old_name, new_name)
	var root: Node = _plugin().get_editor_interface().get_edited_scene_root() if _plugin() else null
	var open_scene := scene_renames.rename_in_tree(root, old_name, new_name, _editing_node())
	var project := scene_renames.rename_in_project(root.scene_file_path if root else "", old_name, new_name)
	_factory().clear_variable_picker_cache()
	_factory().refresh_variable_pickers(_graph_edit())
	_save.call()
	_mark_scene_unsaved.call()
	return {"open_graph": open_graph, "open_scene": open_scene, "project_scenes": int(project.get("scenes", 0)),
		"project_bricks": int(project.get("bricks", 0))}

func rename_variable_references_in_open_graph(scope: String, old_name: String, new_name: String) -> int:
	if old_name.strip_edges() == "" or new_name.strip_edges() == "" or old_name == new_name:
		return 0
	if not _graph_edit() or not is_instance_valid(_graph_edit()):
		return 0
	var nodes := []
	var records := []
	for child in _graph_edit().get_children():
		if not (child is GraphNode):
			continue
		nodes.append(child)
		records.append({"category": str(child.category),
			"brick_type": str(child.brick_type),
			"properties": child.properties})
	# Native rename (registry variable bindings by scope); returns changed copies.
	var result: Dictionary = GDLinkEditorGraph.rename_variable_references(records, scope, old_name, new_name)
	for change in result.changed:
		var child: BrickNode = nodes[int(change.index)]
		child.properties = change.properties
		var content = child.get_node_or_null("ContentContainer")
		if content:
			_factory().controls._refresh_variable_picker_controls(content, change.properties)
	return int(result.count)

func rename_variable_references_in_saved_metadata(target_node: Node, scope: String, old_name: String,
		new_name: String) -> int:
	return scene_renames.rename_metadata(target_node, scope, old_name, new_name)
# ---- host edits: clear all bricks, rename the runtime node -----------------------------------------------------------

## Clear every brick of the selected host: GraphNodes, stored logic and its GDLink runtime nodes; one undo step.
func clear_all_bricks() -> void:
	var host = _selected_object()
	if not host:
		return
	var state_before = _snapshot.call()
	# Free the visual bricks immediately (not queued: prevents a save race).
	for child in _graph_edit().get_children():
		if child is GraphNode:
			child.free()
	_persistence_p.call().clear_bricks(host)
	# Deep clear: the host's runtime nodes go too.
	var runtimes_to_remove = []
	for child in host.get_children():
		if _is_runtime_node.call(child):
			runtimes_to_remove.append(child)
	for rt in runtimes_to_remove:
		rt.queue_free()
	_frames_cleared.call()
	_clear_selection.call("frames")
	_mark_scene_unsaved.call()
	_local_variables_changed.call()
	_record_undo.call("Clear all bricks", state_before)
	if _state_panel():
		_dots_changed.call()
	UIComponents.notice("Cleared all bricks from %s. Save the scene to keep the change." % host.name)

## Rename the selected host's runtime node and remember the name on the host.
func rename_runtime(runtime: Node, new_name: String) -> void:
	var host = _selected_object()
	if not runtime or not host:
		return
	if new_name and new_name != runtime.name:
		runtime.name = new_name
		host.set_meta("logic_brick_runtime_name", new_name)
		_mark_scene_unsaved.call()
