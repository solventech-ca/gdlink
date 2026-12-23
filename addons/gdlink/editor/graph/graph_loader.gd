@tool
extends RefCounted

## Loading and saving the edited graph, split out of LogicBricksEditor (2.0.0-beta1 B4): building the bricks and
## connections of the selected node's graph and laying them out in one pass, saving the graph back through
## PersistenceManager (visible, hidden and persisted connections), flushing before a scene save, repairing bad State
## masks and stale connections, and attaching the node's GDLinkRuntime. The editor owns the graph and the flags these
## use, through `_e`; it keeps load_bricks / save_bricks / flush_for_scene_save as its public calls.

const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const ConnectionManager = preload("res://addons/gdlink/editor/graph/connection_manager.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const GlobalBricks = preload("res://addons/gdlink/editor/states/global_bricks.gd")

var _e  # the LogicBricksEditor this loader belongs to


func _init(editor) -> void:
	_e = editor

func load_bricks():
	var load_start_ms = Time.get_ticks_msec()
	if not _e._editing_node:
		return

	# Reset column tracking for auto-stacking
	_e.columns.reset_tracking()

	# SAFETY: Prevent saving while we are clearing the graph!
	_e.loading_brick_object = _e._editing_node
	_e.loading_start_time = Time.get_ticks_msec()
	_e.pending_save_after_load = false
	# Clear any stale debounce data from previous node
	_e.property_edits.discard_pending_change()
	_e._restoring_state = true  # Block property signals during load

	# Hide the graph while loading.
	var was_visible = true
	if _e.graph_edit:
		was_visible = _e.graph_edit.visible
		_e.graph_edit.visible = false
	# Clear any active drag transaction when loading new bricks.
	# This prevents drag state from bleeding between different nodes
	_e._drag_transaction_active = false
	_e._drag_state_before = {}
	_e._pre_drag_positions.clear()

	# Clear ALL existing bricks immediately (not queue_free - that's async!)
	_e._explicit_connection_removals.clear()
	_e.graph_edit.clear_connections()
	_e.state_view.hidden_connections.clear()
	for child in _e.graph_edit.get_children():
		if child is GraphNode:
			child.free()  # Immediate removal, not queued

	# Load brick data
	var data = _e.persistence_manager.load_bricks(_e._editing_node)
	var bricks_to_load: Array = data.get("bricks", [])
	var connections_to_load: Array = data.get("connections", [])
	var load_plan: Dictionary = _e._native_metadata.plan_graph_load(bricks_to_load, connections_to_load)
	bricks_to_load = load_plan.get("bricks", bricks_to_load)
	connections_to_load = load_plan.get("connections", connections_to_load)

	if _e._editing_node:
		# Load State Data
		var initial_state = _e._editing_node.get_meta("initial_state", 0)
		_e.state_panel.set_initial_state(initial_state)
		# Restore the state view mode (default: side_by_side)
		var saved_view_mode = data.get("state_view_mode", "side_by_side")

		# Load state metadata (names and colors)
		_e._state_metadata = data.get("_state_metadata", {}).duplicate()
		if _e.state_panel:
			_e.state_panel.set_state_names(_e._editing_node.get_meta("state_names", {}))
		if saved_view_mode == "side_by_side":
			_e.state_view_mode = _e.StateViewMode.SIDE_BY_SIDE
		else:
			_e.state_view_mode = _e.StateViewMode.IN_PLACE

		# Sync the view mode button with the loaded state
		if _e.state_panel and _e.state_panel.has_meta("view_mode_button"):
			var view_mode_btn = _e.state_panel.get_meta("view_mode_button")
			if view_mode_btn:
				# Set button state without triggering toggled signal (prevents double layout)
				view_mode_btn.set_pressed_no_signal(_e.state_view_mode == _e.StateViewMode.SIDE_BY_SIDE)

		# Restore the active state color
		var active_color_html = data.get("active_state_color", "#FF4C4C")
		if _e.state_panel:
			_e.state_panel.update_editing_color(Color(active_color_html))

		# Restore per-state colors
		var state_colors = data.get("state_colors", {})
		_e._editing_node.set_meta("state_colors", state_colors)

		# The state panel keeps its own visibility when switching objects (less disruptive);
		# the visible-state mask is not saved per object.

	# Create bricks
	var brick_index = 0
	var loaded_bricks_by_name := {}
	for brick_data in bricks_to_load:
		# Every editor record names its brick_type; a record without one cannot be built.
		if brick_data.has("type") and not brick_data.has("brick_type"):
			push_error("GDLink: brick #%d ('%s') on '%s' has no brick_type and was skipped." % [brick_index,
					brick_data.get("name", "unnamed"), _e._editing_node.name])
			brick_index += 1
			continue  # Skip this brick, but continue loading others

		brick_index += 1
		var brick = _e.brick_factory.create_brick(brick_data, _e.graph_edit)
		if brick:
			loaded_bricks_by_name[brick.name] = brick

			_e._connect_property_signals(brick)

			# Update jump/gravity property visibility based on saved character_jump state
			# Do this AFTER connecting signals so checkbox state is correct
			var brick_type = brick.brick_type
			if (brick_type == "Motion2D" or brick_type == "Motion3D"):
				var content = brick.get_node_or_null("ContentContainer")
				if content:
					# Get jump state from the actual checkbox control, not just metadata
					var jump_checkbox = null
					for container in content.get_children():
						if container.has_meta("property_name") and container.get_meta("property_name") == "character_jump":
							for child in container.get_children():
								if child is CheckBox:
									jump_checkbox = child
									break
							break

					var is_jump_enabled = false
					if jump_checkbox:
						is_jump_enabled = jump_checkbox.button_pressed
					else:
						# Fallback to metadata if checkbox not found
						var props = brick.properties
						is_jump_enabled = props.get("character_jump", false)

					_e.brick_factory.update_brick_visibility(brick, content, is_jump_enabled)

	# Every brick is built: its height comes from reset_size() below, valid at once (no frame has to pass).
	for brick_data in bricks_to_load:
		var brick = loaded_bricks_by_name.get(str(brick_data.get("name", "")), null)
		if brick and brick is GraphNode:
			brick.reset_size()
			_e.brick_factory.enforce_brick_width(brick)
	_e.columns.track_loaded(bricks_to_load, loaded_bricks_by_name)

	# Track stale connections (connections to non-existent bricks)
	var stale_connections = 0
	var valid_connections = []

	for conn in connections_to_load:
		var from_node_name = conn.get("from_brick", "")
		var to_node_name = conn.get("to_brick", "")
		var from_node = loaded_bricks_by_name.get(str(from_node_name), null)
		var to_node = loaded_bricks_by_name.get(str(to_node_name), null)

		# Clamp ports to 0 (BrickFactory only enables slot 0).
		# This fixes "Index p_port_idx = 1 is out of bounds" errors from old data using multiple input ports
		var from_port = 0
		var to_port = 0

		# Update the data dictionary so save_bricks writes the corrected port
		conn["from_port"] = 0
		conn["to_port"] = 0

		if from_node and to_node:
			# Validate ports are non-negative (Sanitization)
			if from_port >= 0 and to_port >= 0:
				var from_category = from_node.category
				var to_category = to_node.category
				if not ConnectionManager.is_category_edge_allowed(from_category, to_category):
					stale_connections += 1
					continue
				_e.graph_edit.connect_node(from_node_name, from_port, to_node_name, to_port)
				valid_connections.append(conn)
		else:
			# This is a stale connection - brick was deleted but connection wasn't cleaned up
			stale_connections += 1
	# If we found stale connections, silently discard them
	# Do NOT save automatically - that would mark scene as dirty
	# User should save the scene manually to persist the cleanup

	# Attach runtime if needed
	if bricks_to_load.size() > 0:
		_ensure_runtime_attached()  # Auto-attach runtime if bricks exist

	# Clear hidden connections cache from previous object
	# This prevents leaking connections between different objects
	_e.state_view.hidden_connections.clear()

	# Refresh visibility to match the State panel mask
	if _e.state_panel:
		# Run Sanitize First to fix any bad masks or phantom persistent connections
		_sanitize_project_data()

	_e.loading_brick_object = null  # Clear loading tracker once load completes

	# A save requested while loading is dropped: saving right after a load would mark the scene modified.
	if _e.pending_save_after_load:
		_e.pending_save_after_load = false

	if _e.pending_selected_object and _e.pending_selected_object != _e.selected_object:
		var queued_obj = _e.pending_selected_object
		_e.pending_selected_object = null
		if queued_obj and is_instance_valid(queued_obj):
			_e.call_deferred("set_selected_object", queued_obj)

	# Update local variables panel after loading
	_e._update_local_vars_panel()
	_e.state_lanes._update_state_panel_dots() # Sync state panel visuals (dots) with loaded content

	_e._show_unloaded_notice(PersistenceManager.unloaded_bricks(_e._editing_node))

	# Show the graph again, then one layout pass: State visibility, columns or lanes, frames. Sizes come from
	# reset_size(), which counts only controls visible in the tree, so the graph is shown first; the graph is laid
	# out when load_bricks returns.
	_e.graph_edit.visible = was_visible
	_e._layout_now()
	# Once more at the end of the frame: a variable picker (OptionButton) sets its size in a deferred call of the engine's.
	_e._queue_states_refresh()
	if _e._editing_node and is_instance_valid(_e._editing_node):
		_e.view_focus.enter(_e._view_key())

	# Live visual debug: selection changes can enter load_bricks() while the
	# graph is still empty/deferred. Send the focus after load/layout has produced
	# the real GraphNode ids so an active play session can switch inspected graphs.
	_e.call_deferred("_notify_visual_debug_focus_changed")

	# Reset dirty flag after loading - node starts clean
	_e._node_dirty = false
	# Capture clean state for undo dirty tracking (per-node)
	if _e._editing_node:
		var node_id = _e._editing_node.get_instance_id()
		_e._clean_states[node_id] = _e.history._serialize_graph_state()
		# Global groups edited outside this editor (by hand, or by an older build) can be out of step: say so.
		for problem in GlobalBricks.problems(_e._clean_states[node_id]):
			push_warning("GDLink %s: %s" % [_e._editing_node.name, problem])
	# Capture pre-property state so next property edit has a valid "before" snapshot
	_e.property_edits.set_baseline(_e.history._serialize_graph_state())

	# Clear restoring state with DOUBLE defer to ensure it stays true for all deferred signals
	# Single defer isn't enough - deferred signals might fire in same frame as _clear_restoring_state
	# Double defer ensures _restoring_state stays true through ALL deferred signal executions
	_e.call_deferred("_deferred_clear_restoring_state")

func flush_for_scene_save() -> void:
	_e._flush_property_debounce()
	# Only an edited graph is written back (with a prefab instance selected, every scene save - F5
	# included - re-serialised its untouched graph onto the instance, and the scene kept the whole graph as an
	# override that hid every later change to the prefab).
	if _e._node_dirty:
		save_bricks(true)

func save_bricks(force: bool = false):
	if not _e._editing_node or not is_instance_valid(_e._editing_node):
		return

	if _e.loading_brick_object == _e._editing_node and not force:
		# A load or undo apply is still building the graph (a brick resizing or a control signalling on the way). Never
		# save a partly built graph: load_bricks / _apply_graph_state always clear the flag when they finish.
		# (No wall-clock timeout: on big graphs it fired mid-load, e.g. from a brick resize, and saved a partial graph.)
		_e.pending_save_after_load = true
		return

	if not is_instance_valid(_e.graph_edit):
		return

	# Do not save an empty graph when bricks were expected (guards against a half-finished load).
	# This protects against saving during a cleared-for-reload state
	var bricks = []
	for child in _e.graph_edit.get_children():
		if child is GraphNode and is_instance_valid(child):
			# Skip state headers (UI elements only, not bricks)
			if child.name.begins_with("StateHeader"):
				continue

			var brick_data = _e.brick_factory.serialize_brick(child)
			if brick_data:
				bricks.append(brick_data)

	# NOTE: Race condition guard (empty graph over existing data) is handled by
	# PersistenceManager.validate_before_save() — no need to duplicate here.

	# Connections: visible + hidden edges, plus persisted edges GraphEdit does not show. GraphEdit holds only the current
	# State and the hidden-edge cache can be incomplete during editor transitions, so an absent edge is not a deletion
	# unless the user disconnected it (native merge).
	var brick_ids := []
	for brick in bricks:
		brick_ids.append(str(brick.get("name", "")))
	var persisted_data: Dictionary = PersistenceManager.read_graph(_e._editing_node)
	var connections: Array = GDLinkEditorGraph.merge_save_connections(_e.state_view.active_edges(),
			_e.state_view.hidden_connections,
		persisted_data.get("connections", []), _e._explicit_connection_removals, brick_ids)

	_e.pending_save_after_load = false

	# Convert state_view_mode enum to string for persistence
	var view_mode_str = "side_by_side" if _e.state_view_mode == _e.StateViewMode.SIDE_BY_SIDE else "in_place"

	# Active state color and state colors, for saving.
	var active_color = "#FF4C4C"
	if _e.state_panel:
		active_color = _e.state_panel._style_box_editing.border_color.to_html()

	var state_colors = _e._editing_node.get_meta("state_colors", {}) if _e._editing_node else {}

	var saved: bool = _e.persistence_manager.save_bricks(_e._editing_node, bricks, connections, view_mode_str,
			_e._editing_node.get_meta("state_names", {}) if _e._editing_node else {}, active_color, state_colors)
	# A save the persistence guard aborted keeps the pending disconnections for the next save.
	if saved:
		_e._explicit_connection_removals.clear()

	# NOTE: Post-save integrity (brick count, hash) is verified inside
	# PersistenceManager.save_bricks() via verify_save_integrity().
	# Don't update clean state here! Clean state should only be captured after load_bricks(),
	# not after every save. Otherwise when user adds a brick and saves, the clean state gets updated
	# to include that brick, and undo can't detect we're back to the original state.
	# Clean state = "state when scene was loaded", not "state after last save"

	_e.bricks_changed.emit()

## Automatically attach runtime node if it doesn't exist
func _ensure_runtime_attached():
	if not _e._editing_node:
		return

	# Detect PARENT of editing node if redirection happened
	var target = _e._editing_node
	# If the editing node is already a runtime child, attach to the main object (selected_object).
	var parent_node = _e.selected_object if _e.selected_object else target

	# Check if runtime node already exists (using saved name or default)
	var runtime_name = parent_node.get_meta("logic_brick_runtime_name", "GDLinkRuntime")
	var existing_runtime = null
	if runtime_name and not runtime_name.is_empty():
		existing_runtime = parent_node.get_node_or_null(NodePath(str(runtime_name)))
		if not _e._is_runtime_node(existing_runtime):
			existing_runtime = null

	# Fallback: metadata missing or the node was renamed in the Scene dock - find it by class.
	if not existing_runtime:
		for child in parent_node.get_children():
			if _e._is_runtime_node(child):
				existing_runtime = child
				break
		if existing_runtime:
			parent_node.set_meta("logic_brick_runtime_name", existing_runtime.name)

	if existing_runtime:
		if existing_runtime.owner != null:
			return  # already set up
		# Runtime exists but would not be saved with the scene: fix its owner
		if parent_node.is_inside_tree():
			existing_runtime.owner = parent_node.get_tree().edited_scene_root
		if _e.editor_plugin:
			_e.editor_plugin.get_editor_interface().mark_scene_as_unsaved()
		return

	var stale = parent_node.get_node_or_null(NodePath(str(runtime_name)))
	if stale and not _e._is_runtime_node(stale):
		push_warning(("GDLink: %s/%s is a plain %s, not a GDLinkRuntime (GDLink 2.0 does not convert 1.x runtimes); a new "
				+ "GDLinkRuntime node was added.") % [parent_node.name, stale.name, stale.get_class()])
	var runtime_node: Node = _e._new_runtime_node()
	parent_node.add_child(runtime_node, true)  # readable name if a stale node holds "GDLinkRuntime"
	if parent_node.is_inside_tree():
		runtime_node.owner = parent_node.get_tree().edited_scene_root


	# Mark scene as modified
	if _e.editor_plugin:
		_e.editor_plugin.get_editor_interface().mark_scene_as_unsaved()

## Repairs corrupted metadata and connections
func _sanitize_project_data():
	# Only print and save if we actually fix something
	# This prevents marking scenes as dirty when nothing is broken
	var fixed_masks = 0
	var removed_conns = 0
	var actually_modified = false

	# 0. Remove old StateHeader bricks from saved metadata (older saves)
	if _e._editing_node and _e._editing_node.has_meta("logic_bricks_data"):
		var data = PersistenceManager.read_graph(_e._editing_node)
		var bricks = data.get("bricks", [])
		var cleaned_bricks = []
		var removed_headers = 0

		for brick_data in bricks:
			var brick_name = brick_data.get("name", "")
			# Skip StateHeader bricks (they shouldn't be saved)
			if brick_name.begins_with("StateHeader_"):
				removed_headers += 1
				continue
			cleaned_bricks.append(brick_data)

		if removed_headers > 0:
			data["bricks"] = cleaned_bricks
			PersistenceManager.write_graph(_e._editing_node, data)
			fixed_masks += removed_headers  # Trigger save

	# 1. Fix broken State Masks
	for child in _e.graph_edit.get_children():
		if child is GraphNode:
			var props = child.properties
			# Fix A: Missing mask -> Default to State 1
			if not props.has("state_mask"):
				props["state_mask"] = 1
				child.properties = props
				fixed_masks += 1

			var mask = props.get("state_mask", 1)

			# Fix B: Encoded as string/float
			if typeof(mask) != TYPE_INT:
				mask = int(mask)
				props["state_mask"] = mask
				child.properties = props
				fixed_masks += 1

			# Fix C: Zero mask (phantom brick) -> Default to State 1
			if mask == 0:
				mask = 1
				props["state_mask"] = mask
				child.properties = props
				fixed_masks += 1

			# Fix D: Negative mask (corrupted) -> Default to State 1
			if mask < 0:
				mask = 1
				props["state_mask"] = mask
				child.properties = props
				fixed_masks += 1

	# 2. Fix Duplicate/Bad Connections in Persistence
	# We rely on _filter to clean visual, but we must also clean the 'hidden' stash if it loaded trash
	var clean_hidden = []
	var seen_keys = {}

	for conn in _e.state_view.hidden_connections:
		var key = "%s:%d->%s:%d" % [conn.get("from_node"), conn.get("from_port"), conn.get("to_node"), conn.get("to_port")]

		# Check Self-Connection
		if conn.get("from_node") == conn.get("to_node"):
			removed_conns += 1
			continue

		# Check Negative Port
		if int(conn.get("from_port", -1)) < 0 or int(conn.get("to_port", -1)) < 0:
			removed_conns += 1
			continue

		# Check Duplicate
		if key in seen_keys:
			removed_conns += 1
			continue

		seen_keys[key] = true
		clean_hidden.append(conn)

	if removed_conns > 0:
		_e.state_view.hidden_connections = clean_hidden

	# Loading never widens a Listener's State mask to its Gate's: a Listener runs only in the States it is set to.

	if fixed_masks > 0 or removed_conns > 0:
		# Automatic corrections are not saved here: the graph is marked dirty and saved on the next node switch,
		# so loading a scene never marks it modified by itself.
		if not _e._restoring_state:
			_e._node_dirty = true

# Store hidden connections for restoration
