@tool
extends RefCounted

## Undo and redo for the editor graph, split out of LogicBricksEditor (2.0.0-beta1 B4): recording an edit's undo step,
## the full graph snapshot (bricks, visible and hidden connections, State metadata) taken through the native
## GDLinkEditorGraph, and applying a snapshot back to the graph (bricks, connections, one layout pass, one save). The
## editor owns the graph, the undo managers and the flags these use, through `_e`.

const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const ConnectionManager = preload("res://addons/gdlink/editor/graph/connection_manager.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

var _e  # the LogicBricksEditor this history belongs to


func _init(editor) -> void:
	_e = editor

## One undo step with an explicit before / after delta (State rename records only the names it changed).
func _record_edit_undo_delta(description: String, before: Dictionary, after: Dictionary) -> void:
	if _e.current_undo_manager:
		_e.current_undo_manager.record_change(description, before, after)

## One undo step for an edit command (the commands call this; the undo manager is per edited graph).
func _record_edit_undo(description: String, state_before: Dictionary) -> void:
	if _e.current_undo_manager:
		var state_after = _serialize_graph_state()
		_e.current_undo_manager.record_change(description, state_before, state_after)

# Graph context menus: frame, brick, background, Shift+A. Choices become editor commands.

## Execute undo operation and apply previous state
func _perform_undo() -> void:
	# Flush any pending debounced property change before undoing
	_e._flush_property_debounce()

	# Cancel any pending drag operation first
	if _e._drag_transaction_active:
		_e._drag_transaction_active = false
		_e._drag_state_before = {}
		_e._pre_drag_positions.clear()

	if not _e.current_undo_manager:
		return

	var state_to_apply = _e.current_undo_manager.undo()
	if state_to_apply.is_empty():
		return

	_apply_graph_state(state_to_apply)  # lays the graph out too

	# Update pre-property state after undo so next edit has correct baseline
	_e.property_edits.set_baseline(_serialize_graph_state())
	if _e.state_panel:
		_e.state_lanes._update_state_panel_dots()

## Execute redo operation and apply next state
func _perform_redo() -> void:
	# Flush any pending debounced property change before redoing
	_e._flush_property_debounce()

	# Cancel any pending drag operation first
	if _e._drag_transaction_active:
		_e._drag_transaction_active = false
		_e._drag_state_before = {}
		_e._pre_drag_positions.clear()

	if not _e.current_undo_manager:
		return

	var state_to_apply = _e.current_undo_manager.redo()
	if state_to_apply.is_empty():
		return

	_apply_graph_state(state_to_apply)  # lays the graph out too

	# Update pre-property state after redo so next edit has correct baseline
	_e.property_edits.set_baseline(_serialize_graph_state())
	if _e.state_panel:
		_e.state_lanes._update_state_panel_dots()

## Check if current graph state matches the clean state (last save/load).
## Returns true if at clean state, false otherwise.
func _is_at_clean_state() -> bool:
	if not _e._editing_node or not _e.current_undo_manager:
		return false

	var node_id = _e._editing_node.get_instance_id()
	if not _e._clean_states.has(node_id):
		return false  # No clean state captured yet for this node

	var current_state = _serialize_graph_state()
	var clean_state = _e._clean_states[node_id]

	# Check if brick counts match
	if current_state.size() != clean_state.size():
		return false

	return _e.current_undo_manager._states_equal(current_state, clean_state)

## Apply a captured state snapshot to the graph
func _apply_graph_state(state: Dictionary) -> void:
	if state.is_empty():
		return


	# Handle special metadata keys (node-level, not brick-level)
	if state.has("_initial_state") and _e.selected_object:
		_e.selected_object.set_meta("initial_state", state["_initial_state"])
		if _e.state_panel:
			_e.state_panel.set_initial_state(state["_initial_state"])

	if state.has("_state_names") and _e._editing_node:
		var current_names = _e._editing_node.get_meta("state_names", {})
		for state_idx in state["_state_names"].keys():
			var name_value = state["_state_names"][state_idx]
			if name_value.is_empty():
				current_names.erase(state_idx)
			else:
				current_names[state_idx] = name_value
		_e._editing_node.set_meta("state_names", current_names)
		if _e.state_panel:
			_e.state_panel.set_state_names(current_names)  # the panel shows the restored names

	# A full empty graph still carries its connection list. Undo must remove its last brick.
	var data_keys = state.keys().filter(func(k): return not k.begins_with("_"))
	if data_keys.is_empty() and not state.has("_connections"):
		return

	# Disable save and validation during state application
	_e.loading_brick_object = _e._editing_node  # Prevent save during restore
	_e.loading_start_time = Time.get_ticks_msec()  # reset the timeout to prevent false warnings
	_e._restoring_state = true  # prevent re-entrancy (validation, auto-insert, undo recording)

	# 1. Delete nodes that are in the graph but not in the snapshot.
	var nodes_to_delete = []
	var current_nodes = []
	for child in _e.graph_edit.get_children():
		if not child is GraphNode:
			continue

		# Skip UI elements (StateHeaders) - they're not part of undo snapshots
		if child.name.begins_with("StateHeader"):
			continue

		current_nodes.append(child.name)
		if not state.has(child.name):
			nodes_to_delete.append(child)

	var nodes_to_delete_names = []
	for n in nodes_to_delete:
		nodes_to_delete_names.append(n.name)

	for node in nodes_to_delete:
		# Remove immediately, not deferred
		_e.graph_edit.remove_child(node)
		node.queue_free()

	# 2. Restore or update nodes that are in the snapshot.
	for node_name in state.keys():
		# Skip metadata keys (not actual bricks) — all meta keys start with "_"
		if node_name.begins_with("_"):
			continue

		var props = state[node_name]
		var node = _e.graph_edit.get_node_or_null(NodePath(node_name))

		# If node doesn't exist, create it
		if not node or not node is GraphNode:
			var brick_type = props.get("brick_type", "")
			var brick_category = props.get("brick_category", "")

			# Fall back to "category" if "brick_category" is empty (older snapshots)
			if brick_category == "":
				brick_category = props.get("category", "")

			if brick_type != "" and brick_category != "":
				# Create the brick with proper structure
				var brick_data = {
					"category": brick_category,
					"brick_type": brick_type,
					"position": props.get("position_offset", Vector2.ZERO),
					"properties": props.get("properties", {}),
					"enabled": props.get("enabled", true),
					"brick_name": props.get("brick_name", ""),
					"expanded": props.get("expanded", false),
					"user_hidden": props.get("user_hidden", false),
					"global": props.get("global", {}),
				}
				node = _e.brick_factory.create_brick(brick_data, _e.graph_edit)
				if node:
					node.name = node_name
					# create_brick usually parents the node already; add it only if it did not.
					if not node.get_parent():
						_e.graph_edit.add_child(node)
					_e._connect_property_signals(node)
				else:
					push_warning("GDLink: could not recreate brick '%s' while restoring the undo step." % node_name)
			else:
				push_warning("GDLink: the undo step for brick '%s' has no brick type (type=%s, category=%s)." % [node_name,
						brick_type, brick_category])

		if not node:
			push_warning("GDLink: Failed to restore node %s - skipping" % node_name)
			continue

		# Global group: a snapshot stores it only for a Global copy, so its absence means "not Global".
		var restored_global = props.get("global", {})
		node.global_group = (restored_global as Dictionary).duplicate(true) if restored_global is Dictionary else {}
		_e.brick_factory.update_global_button(node)

		# Restore position
		if props.has("position_offset"):
			node.position_offset = props.position_offset

		# Restore size
		if props.has("size"):
			node.size = props.size

		# Restore properties (controls are rebuilt only for a brick whose properties the step changes)
		if props.has("properties"):
			var properties_changed: bool = props.properties != node.properties
			node.properties = props.properties.duplicate(true)
			node.debug_verbose = props.get("debug_verbose", props.properties.get("verbose", false))
			if properties_changed:
				_e.brick_factory.update_brick_controls(node)

		# Restore brick name
		if props.has("brick_name"):
			node.brick_name = props.brick_name
			var name_edit = node.find_child("BrickNameEdit", true, false)
			if name_edit and name_edit is LineEdit:
				name_edit.text = props.brick_name
			# Update title
			var bt = node.brick_type
			if props.brick_name.strip_edges() != "":
				var display = props.brick_name
				if display.length() > 36:
					display = display.substr(0, 36) + "..."
				node.title = bt + " - " + display
			else:
				node.title = bt

		# Restore enabled state
		if props.has("enabled"):
			node.enabled = props.enabled
			var enable_cb = node.find_child("EnableCheckbox", true, false)
			if enable_cb and enable_cb is CheckBox:
				enable_cb.button_pressed = props.enabled

		# Restore expanded state
		if props.has("expanded"):
			node.expanded = props.expanded
			var content_container = node.get_node_or_null("ContentContainer")
			if content_container:
				content_container.visible = props.expanded

		# Restore user hidden state
		if props.has("user_hidden"):
			node.user_hidden = props.user_hidden
			node.visible = not props.user_hidden

		# Restore color
		if props.has("brick_color"):
			if props.brick_color != null:
				# Custom color - apply default style FIRST, then custom color
				node.brick_color = props.brick_color
				var category_name = props.get("brick_category", props.get("category", ""))
				_e.brick_factory._apply_brick_style(node, category_name)

				# Re-apply custom color AFTER default styling (fixes undo color loss)
				var custom_color = props.brick_color
				if custom_color is String:
					custom_color = Color(custom_color)

				# Apply custom color to panel
				var style_panel = node.get_theme_stylebox("panel").duplicate()
				if style_panel is StyleBoxFlat:
					style_panel.border_color = custom_color
					style_panel.set_border_width(SIDE_LEFT, 5)
					style_panel.bg_color = Color("#1E1E1E").blend(custom_color * 0.15)
					node.add_theme_stylebox_override("panel", style_panel)

				# Apply custom color to selected panel
				var style_panel_selected = node.get_theme_stylebox("panel_selected").duplicate()
				if style_panel_selected is StyleBoxFlat:
					style_panel_selected.bg_color = Color("#1E1E1E").blend(custom_color * 0.15).lightened(0.05)
					node.add_theme_stylebox_override("panel_selected", style_panel_selected)

				# Apply custom color to titlebar
				var style_title = node.get_theme_stylebox("titlebar").duplicate()
				if style_title is StyleBoxFlat:
					style_title.bg_color = custom_color.darkened(0.6)
					style_title.border_color = custom_color
					node.add_theme_stylebox_override("titlebar", style_title)

				# Apply custom color to selected titlebar
				var style_title_selected = node.get_theme_stylebox("titlebar_selected").duplicate()
				if style_title_selected is StyleBoxFlat:
					var selection_color = Color("#3584E4")  # Blue selection color
					style_title_selected.bg_color = custom_color.darkened(0.6).blend(selection_color * 0.3)
					node.add_theme_stylebox_override("titlebar_selected", style_title_selected)
			else:
				# No custom color - clear any existing custom color and apply default category style
				node.brick_color = null
				var category_value = props.get("brick_category", "")
				if category_value == "":
					category_value = node.category
				if category_value != "" and category_value is String:
					_e.brick_factory._apply_brick_style(node, category_value)

	# 3. Restore connections, then one layout pass (State visibility, lanes or columns, frames). The layout neither
	# saves nor records an undo step: undo must not add a step of its own.
	if state.has("_connections"):
		_apply_connections(state["_connections"])
	_e._layout_now()
	_e.state_lanes._update_state_panel_dots()
	if not data_keys.is_empty():
		_e.loader._ensure_runtime_attached()
	# A rebuilt variable picker (OptionButton) refreshes its size in a deferred call of the engine's; one more layout
	# pass, queued after it, places the bricks on the final heights.
	_e._relayout_after_deferred_sizes.call_deferred()

	# Always save to keep metadata in sync with graph state
	# NOTE: This will mark scene dirty even when undo returns to clean state
	# This is a Godot API limitation - there's no way to clear the dirty flag programmatically
	_e.save_bricks(true)

	# Check if we're back to clean state (for internal tracking only)
	var at_clean_state = _is_at_clean_state()
	if at_clean_state:
		_e._node_dirty = false
	else:
		_e._node_dirty = true

	# Clear restoring state and loading flag
	_e._restoring_state = false
	_e.loading_brick_object = null

## Restore connection list to match snapshot
func _apply_connections(connections: Array) -> void:
	# Undo/redo snapshots are intentional graph edits. Mark persisted edges that
	# are absent from the restored snapshot as removals, so save_bricks() does
	# not resurrect them through its incomplete-visible-graph safety merge.
	var restored_keys := {}
	for conn in connections:
		restored_keys[_e._connection_key(conn.get("from", ""), conn.get("from_port", 0), conn.get("to", ""),
				conn.get("to_port", 0))] = true
	var persisted_data: Dictionary = PersistenceManager.read_graph(_e._editing_node) if _e._editing_node else {}
	for old_conn in persisted_data.get("connections", []):
		var key = _e._connection_key(old_conn.get("from_brick", ""), old_conn.get("from_port", 0), old_conn.get("to_brick",
				""), old_conn.get("to_port", 0))
		if key in restored_keys:
			_e._explicit_connection_removals.erase(key)
		else:
			_e._explicit_connection_removals[key] = true
	# Clear existing connections
	for conn in _e.graph_edit.get_connection_list():
		_e.graph_edit.disconnect_node(conn.from_node, conn.from_port, conn.to_node, conn.to_port)
	_e.state_view.hidden_connections.clear()

	# Restore snapshot connections
	var failed_connections = 0
	var restored := []  # GraphEdit edges actually connected, in snapshot order
	for conn in connections:
		# Sanitize node names (Godot replaces @ with _ in node names)
		var from_name = String(conn.from).replace("@", "_")
		var to_name = String(conn.to).replace("@", "_")

		var from_node = _e.graph_edit.get_node_or_null(NodePath(from_name))
		var to_node = _e.graph_edit.get_node_or_null(NodePath(to_name))

		if from_node and to_node:
			var from_category = from_node.category
			var to_category = to_node.category
			if ConnectionManager.is_category_edge_allowed(from_category, to_category):
				_e.graph_edit.connect_node(from_name, conn.from_port, to_name, conn.to_port)
				restored.append({"from_node": from_name, "from_port": conn.from_port, "to_node": to_name, "to_port": conn.to_port})
			else:
				failed_connections += 1
		else:
			failed_connections += 1

	if failed_connections > 0:
		push_warning("GDLink: %d connection(s) could not be restored" % failed_connections)

	# The stored list takes the snapshot's order (the save merge keeps stored order), so undo / redo across a save puts
	# a restored edge back in its firing position instead of appending it.
	if _e._editing_node:
		var data: Dictionary = PersistenceManager.read_graph(_e._editing_node)
		var stored_by_key := {}
		for old_conn in data.get("connections", []):
			stored_by_key[_e._connection_key(old_conn.get("from_brick", ""), old_conn.get("from_port", 0),
					old_conn.get("to_brick", ""), old_conn.get("to_port", 0))] = old_conn
		var ordered := []
		for conn in restored:
			var key = _e._connection_key(conn.from_node, conn.from_port, conn.to_node, conn.to_port)
			ordered.append(stored_by_key[key] if stored_by_key.has(key) else {"from_brick": conn.from_node,
					"from_port": conn.from_port, "to_brick": conn.to_node, "to_port": conn.to_port})
		data["connections"] = ordered
		PersistenceManager.write_graph(_e._editing_node, data)

func _graph_node_records() -> Array:
	var out := []
	for child in _e.graph_edit.get_children():
		if not child is BrickNode:
			continue
		out.append({"name": child.name, "position_offset": child.position_offset, "metas": child.record()})
	return out

## Capture complete graph state for bulk operations (undo snapshot, native). Connections are in saved order.
func _serialize_graph_state() -> Dictionary:
	var state: Dictionary = GDLinkEditorGraph.snapshot_graph(_graph_node_records(), _e.state_view.active_edges(),
			_e.state_view.hidden_connections, _e._state_metadata)
	if state.has("_connections"):
		state["_connections"] = _in_saved_order(state["_connections"])
	return state

## Visible and hidden State connections for undo/redo snapshots (native), in saved order.
func _serialize_connections() -> Array:
	return _in_saved_order(GDLinkEditorGraph.snapshot_connections(_e.state_view.active_edges(),
			_e.state_view.hidden_connections))

## Snapshot edges ({from, from_port, to, to_port}) sorted into the order a save would write them: the runtime fires a
## brick's outputs in saved order, so undo / redo restores that order too (the stored list is rewritten on apply).
func _in_saved_order(edges: Array) -> Array:
	if not _e._editing_node or edges.size() < 2:
		return edges
	var ids := []
	for child in _e.graph_edit.get_children():
		if child is GraphNode:
			ids.append(String(child.name))
	var saved: Array = GDLinkEditorGraph.merge_save_connections(_e.state_view.active_edges(),
			_e.state_view.hidden_connections,
		PersistenceManager.read_graph(_e._editing_node).get("connections", []), _e._explicit_connection_removals, ids)
	var rank := {}
	for e in saved:
		var key = _e._connection_key(e.get("from_brick", ""), e.get("from_port", 0), e.get("to_brick", ""), e.get("to_port",
				0))
		if not rank.has(key):
			rank[key] = rank.size()
	var keyed := []
	for i in edges.size():
		var e: Dictionary = edges[i]
		var key = _e._connection_key(e.get("from", ""), e.get("from_port", 0), e.get("to", ""), e.get("to_port", 0))
		keyed.append([int(rank.get(key, rank.size() + i)), i, e])
	keyed.sort_custom(func(a, b): return a[0] < b[0] or (a[0] == b[0] and a[1] < b[1]))
	var out := []
	for k in keyed:
		out.append(k[2])
	return out
