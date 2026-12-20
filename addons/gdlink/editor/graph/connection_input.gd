@tool
extends RefCounted

static func brick_at(graph_edit: GraphEdit, graph_pos: Vector2) -> GraphNode:
	var clicked_brick = null
	for child in graph_edit.get_children():
		if child is GraphNode and child.visible:
			if Rect2(child.position_offset, child.size).has_point(graph_pos):
				clicked_brick = child
	return clicked_brick

static func frame_at(frames: Dictionary, graph_pos: Vector2) -> GraphFrame:
	var clicked_frame = null
	for state_idx in frames:
		var frame = frames[state_idx]
		if is_instance_valid(frame) and frame.visible:
			var rect = Rect2(frame.position_offset, frame.size)
			if rect.has_point(graph_pos):
				clicked_frame = frame
	return clicked_frame

## Find the connection closest to the given position (within threshold)
static func find_connection(graph_edit: GraphEdit, pos: Vector2) -> Dictionary:
	# Zoom-aware threshold with multi-offset port detection
	const CLICK_THRESHOLD_SCREEN = 20.0  # screen pixels
	const MIN_THRESHOLD_GRAPH = 10.0  # minimum graph-space pixels
	var click_threshold = max(CLICK_THRESHOLD_SCREEN / graph_edit.zoom, MIN_THRESHOLD_GRAPH)
	var closest_connection = {}
	var closest_distance = click_threshold

	for conn in graph_edit.get_connection_list():
		var from_node = graph_edit.get_node_or_null(NodePath(conn["from_node"]))
		var to_node = graph_edit.get_node_or_null(NodePath(conn["to_node"]))

		if not from_node or not to_node:
			continue

		# Try multiple port_y values - we can't reliably know the exact port position
		# GraphEdit's internal rendering varies by zoom, node size, theme, etc.
		var port_offsets = [25.0, 30.0, 35.0, 40.0, 45.0, 50.0, 55.0]
		var best_distance = INF
		var best_offset = 0.0
		var best_bezier = INF
		var best_straight = INF

		for port_y in port_offsets:
			var from_pos = from_node.position_offset + Vector2(from_node.size.x, port_y)
			var to_pos = to_node.position_offset + Vector2(0, port_y)

			var bezier_dist = _point_to_bezier_distance(pos, from_pos, to_pos)
			var straight_dist = _point_to_line_distance(pos, from_pos, to_pos)
			var distance = min(bezier_dist, straight_dist)

			if distance < best_distance:
				best_distance = distance
				best_offset = port_y
				best_bezier = bezier_dist
				best_straight = straight_dist

		var distance = best_distance

		if distance < closest_distance:
			closest_distance = distance
			closest_connection = conn

	return closest_connection

## Calculate shortest distance from point to cubic Bezier curve (connections are curves)
static func _point_to_bezier_distance(point: Vector2, from_pos: Vector2, to_pos: Vector2) -> float:
	# Calculate Bezier control points (matches GraphEdit's curve rendering)
	var horizontal_distance = abs(to_pos.x - from_pos.x)
	var tangent_length = horizontal_distance * 0.5  # Standard GraphEdit tangent

	# Control points for cubic Bezier (P0 -> C1 -> C2 -> P1)
	var p0 = from_pos
	var c1 = from_pos + Vector2(tangent_length, 0)  # Control point 1 (right from start)
	var c2 = to_pos + Vector2(-tangent_length, 0)   # Control point 2 (left to end)
	var p1 = to_pos

	# Sample the Bezier curve and find minimum distance
	# 50 samples: precise enough to match Godot's own hover highlight
	const NUM_SAMPLES = 50  # More samples = better accuracy, matches white highlight better
	var min_distance = INF

	for i in range(NUM_SAMPLES + 1):
		var t = float(i) / float(NUM_SAMPLES)

		# Cubic Bezier formula: B(t) = (1-t)^3 P0 + 3(1-t)^2 t C1 + 3(1-t) t^2 C2 + t^3 P1
		var t2 = t * t
		var t3 = t2 * t
		var mt = 1.0 - t
		var mt2 = mt * mt
		var mt3 = mt2 * mt

		var curve_point = mt3 * p0 + 3.0 * mt2 * t * c1 + 3.0 * mt * t2 * c2 + t3 * p1
		var distance = point.distance_to(curve_point)

		if distance < min_distance:
			min_distance = distance

	return min_distance

static func _point_to_line_distance(point: Vector2, line_start: Vector2, line_end: Vector2) -> float:
	# Calculate the shortest distance from a point to a line segment
	var line_vec = line_end - line_start
	var point_vec = point - line_start
	var line_len_sq = line_vec.length_squared()

	if line_len_sq == 0:
		return point_vec.length()

	# Project point onto line (clamped to segment)
	var t = clamp(point_vec.dot(line_vec) / line_len_sq, 0.0, 1.0)
	var projection = line_start + t * line_vec

	return (point - projection).length()
