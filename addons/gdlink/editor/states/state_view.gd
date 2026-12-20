@tool
extends RefCounted

## The visible graph and the connections kept off-screen for other states or hidden bricks.
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

var graph_edit: GraphEdit
var hidden_connections: Array[Dictionary] = []

func show_states(mask: int) -> void:
	# Filter ALL graph nodes based on their state_mask property
	# Nothing selected (mask 0): show State 1 so the graph is never empty.
	var effective_mask = mask
	if effective_mask == 0: effective_mask = 1 # Show State 1 by default

	for child in graph_edit.get_children():
		if child is GraphNode:
			# User-hidden takes highest priority
			if child.user_hidden:
				child.visible = false
				continue

			# Check state_mask for visibility
			var props = child.properties
			var state = int(props.get("state_mask", 1))

			# Mask 65535 is ALWAYS visible (Global)
			if state == 65535:
				child.visible = true
			else:
				child.visible = (state & effective_mask) != 0

	# Filter connections - hide if either endpoint is hidden
	filter_connections()

func filter_connections():
	if not is_instance_valid(graph_edit): return
	# All edges (active + hidden) re-projected for the visible lanes: an edge shows only when both ends are visible.
	# The lane view is a projection; the hidden list keeps every edge as stored (native partition).
	var edges := []
	for conn in graph_edit.get_connection_list():
		edges.append({
			"from_node": conn.get("from_node", ""),
			"from_port": conn.get("from_port", 0),
			"to_node": conn.get("to_node", ""),
			"to_port": conn.get("to_port", 0)
		})
	edges.append_array(hidden_connections)
	var node_visible := {}
	for child in graph_edit.get_children():
		if child is GraphNode:
			node_visible[String(child.name)] = child.visible
	var split: Dictionary = GDLinkEditorGraph.partition_by_visibility(edges, node_visible)
	graph_edit.clear_connections()
	for e in split["connect"]:
		graph_edit.connect_node(e.from_node, e.from_port, e.to_node, e.to_port)
	_set_hidden_connections(split["hidden"])

## Store connections to hidden nodes and disconnect them from GraphEdit (native partition).
func store_hidden_edges():
	var user_hidden := {}
	for child in graph_edit.get_children():
		if child is BrickNode:
			user_hidden[String(child.name)] = child.user_hidden
	var split: Dictionary = GDLinkEditorGraph.partition_by_user_hidden(active_edges(), user_hidden)
	for conn in split["hide"]:
		graph_edit.disconnect_node(conn.from_node, conn.from_port, conn.to_node, conn.to_port)
		hidden_connections.append(conn)

## Restore all previously hidden connections
func restore_hidden_edges():
	for conn in hidden_connections:
		graph_edit.connect_node(conn.from_node, conn.from_port, conn.to_node, conn.to_port)
	hidden_connections.clear()

func active_edges() -> Array:
	var out := []
	for conn in graph_edit.get_connection_list():
		out.append(conn)
	return out

func _set_hidden_connections(edges: Array) -> void:
	hidden_connections.clear()
	for conn in edges:
		hidden_connections.append(conn)
