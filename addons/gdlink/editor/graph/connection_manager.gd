@tool
extends RefCounted

## ConnectionManager - Validates and manages brick connections

signal connection_made(from: String, to: String)
signal connection_removed(from: String, to: String)
signal auto_gate_needed(from: String, to: String)

# Connection rules (Listener -> Gate -> Executor) live in native GDLinkEditorMetadata.

static var _native_metadata = null

static func _get_native_metadata():
	if _native_metadata != null:
		return _native_metadata
	if ClassDB.class_exists("GDLinkEditorMetadata"):
		_native_metadata = ClassDB.instantiate("GDLinkEditorMetadata")
	return _native_metadata

static func get_allowed_connection_targets(from_category: String) -> Array:
	return _get_native_metadata().get_allowed_connection_targets(from_category)

static func is_category_edge_allowed(from_category: String, to_category: String) -> bool:
	return _get_native_metadata().is_category_edge_allowed(from_category, to_category)

func validate_connection(from_node: String, _from_port: int, to_node: String, _to_port: int,
		graph_edit: GraphEdit) -> bool:
	# Get the GraphNode objects
	var from_brick = graph_edit.get_node_or_null(from_node)
	var to_brick = graph_edit.get_node_or_null(to_node)

	if not from_brick or not to_brick:
		push_warning("GDLink: connection refused: a brick was not found.")
		return false

	# Get categories
	var from_category = from_brick.category
	var to_category = to_brick.category

	# Special case: Listener -> Executor (auto-insert gate)
	if from_category == "Listener" and to_category == "Executor":
		auto_gate_needed.emit(from_node, to_node)
		return false  # Prevent direct connection

	# Validate connection rule
	if not is_category_edge_allowed(from_category, to_category):
		push_warning("GDLink: a %s cannot connect to a %s." % [from_category, to_category])
		return false

	connection_made.emit(from_node, to_node)
	return true


func _find_chains_from_listener(listener: String, conn_map: Dictionary, current_chain: Array, chains: Array,
		graph_edit: GraphEdit):
	current_chain.append(listener)

	# Check if we have a complete chain
	if current_chain.size() == 3:
		var last_node = graph_edit.get_node_or_null(current_chain[-1])
		if last_node and last_node.category == "Executor":
			chains.append(current_chain.duplicate())
		current_chain.pop_back()
		return

	# Continue building chain
	if listener in conn_map:
		for next_node in conn_map[listener]:
			_find_chains_from_listener(next_node, conn_map, current_chain, chains, graph_edit)

	current_chain.pop_back()
