@tool
extends RefCounted

## Switch the active graph and its per-node undo manager when the scene selection changes.
const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")
const UndoRedoManager = preload("res://addons/gdlink/editor/graph/undo_redo_manager.gd")
var _editor

func _init(editor) -> void:
	_editor = editor

func set_selected_object(obj: Node):
	if obj and is_instance_valid(obj):
		_editor.selected_object_host_context = BrickCatalog.get_host_context_for_node(obj)
		if (_editor.selected_object_host_context == BrickCatalog.HOST_NODE3D
				or _editor.selected_object_host_context == BrickCatalog.HOST_CAMERA3D):
			_editor.selected_object_dimension = "3D"
		else:
			_editor.selected_object_dimension = "2D"
		_editor.brick_factory.selected_dimension = _editor.selected_object_dimension
		_editor.brick_factory.selected_host_context = _editor.selected_object_host_context
		_editor.brick_factory.selected_object = obj
		_editor.brick_factory.clear_variable_picker_cache()

	if obj == _editor.selected_object:
		return

	# Flush any pending debounced property change before switching nodes
	_editor._flush_property_debounce()

	if _editor.pending_selected_object == obj:
		_editor.pending_selected_object = null  # We're now handling the queued selection

	if _editor.loading_brick_object and _editor.loading_brick_object != obj:
		_editor.pending_selected_object = obj
		return
	elif _editor.loading_brick_object == obj:
		# Already in the process of loading this object; nothing else to do.
		return

	# DEFENSIVE SAVE: Ensure current work is saved before switching
	# Only save if node was actually modified to prevent false dirty flags
	if _editor._editing_node and is_instance_valid(_editor._editing_node) and _editor._node_dirty:
		# Loads and undo applies finish before they return, so there is no load to wait for here; save_bricks()
		# itself refuses to save a graph that is still being built.
		_editor.loader.save_bricks()
		_editor._node_dirty = false  # Reset dirty flag after saving

	_editor.view_focus.leave()
	_editor.selected_object = obj
	_editor._editing_node = obj
	_editor.brick_factory.selected_object = obj

	# Detect a proxy logic node (graphs stored on a runtime child), so they are not shown twice.
	# If selected object has no logic but has a child "GDLinkRuntime", edit that instead.
	if obj and obj.get_node_or_null("GDLinkRuntime"):
		var runtime = obj.get_node("GDLinkRuntime")
		# Only redirect if parent has no meta OR if we want to prioritize runtime node
		if not obj.has_meta("logic_bricks_data") or runtime.has_meta("logic_bricks_data"):
			_editor._editing_node = runtime
	_editor.last_loaded_object = _editor._editing_node

	# Update floating window title if active
	if _editor.dock.floating_window and is_instance_valid(_editor.dock.floating_window):
		_editor.dock.floating_window.title = "GDLink - " + obj.name

	# Update Toolbar Label
	var label_node = _editor.get_meta("selected_node_label", null)
	if label_node and is_instance_valid(label_node):
		if _editor._editing_node != obj:
			label_node.text = "Selected: " + obj.name + " (Editing: " + _editor._editing_node.name + ")"
		else:
			label_node.text = "Selected: " + obj.name

	_editor.object_selected.emit(_editor._editing_node)

	# Get or create undo manager for this specific node
	var node_id = _editor._editing_node.get_instance_id()
	if not _editor.undo_managers.has(node_id):
		_editor.undo_managers[node_id] = UndoRedoManager.new()

	_editor.current_undo_manager = _editor.undo_managers[node_id]
	_editor.loader.load_bricks()
	# If a Visual Debug session is live, switch it to this newly shown graph.
	_editor.call_deferred("_notify_visual_debug_focus_changed")

## Called when the editor selection changes
func _on_editor_selection_changed():
	if not _editor.editor_plugin:
		return

	var editor_selection = _editor.editor_plugin.get_editor_interface().get_selection()
	var selected_nodes = editor_selection.get_selected_nodes()

	if selected_nodes.size() > 0:
		var node = selected_nodes[0]
		# Load bricks for Node3D, Node2D, and Control objects
		if node is Node3D or node is Node2D or node is Control:
			set_selected_object(node)
			_editor._update_local_vars_panel()
	else:
		# Save unsaved changes before clearing the editor.
		# Without this, user-created bricks are lost on scene switch because
		# edits.create_brick() defers saving (for undo support) and this branch
		# clears the GraphEdit without going through set_selected_object().
		if _editor._editing_node and is_instance_valid(_editor._editing_node) and _editor._node_dirty:
			_editor.loader.save_bricks()
			_editor._node_dirty = false

		# Clear selection - also clear visual bricks when node is deleted
		_editor.view_focus.leave()
		_editor.selected_object = null
		_editor._editing_node = null  # Null out so _apply_changes() can't force-save empty graph to stale node

		# Update floating window title if active
		if _editor.dock.floating_window and is_instance_valid(_editor.dock.floating_window):
			_editor.dock.floating_window.title = "GDLink"

		# Notify plugin to reset panel title
		_editor.object_selected.emit(null)
		var selection_label = _editor.get_meta("selected_node_label", null)
		if is_instance_valid(selection_label):
			selection_label.text = "No Selection"

		# Nothing is selected, so there is no dimension to filter by. Resetting to "3D"
		# here hid every 2D-only brick until the user happened to reselect a 2D node.
		_editor.selected_object_dimension = ""
		_editor.selected_object_host_context = BrickCatalog.HOST_UNKNOWN
		_editor.last_loaded_object = null

		# Clear all visual bricks when node is deleted
		_editor.graph_edit.clear_connections()
		_editor.state_view.hidden_connections.clear()
		for child in _editor.graph_edit.get_children():
			if child is GraphNode:
				child.free()  # Immediate removal

		_editor._update_local_vars_panel()
		_editor.brick_factory.selected_dimension = ""
		_editor.brick_factory.selected_host_context = BrickCatalog.HOST_UNKNOWN
		_editor.brick_factory.selected_object = null
		_editor.brick_factory.clear_variable_picker_cache()
