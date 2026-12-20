extends GutTest

# ViewFocus (editor/graph/view_focus.gd): added bricks are centred while the graph is small, a large graph zooms to the new
# brick's row, each graph's view is remembered and restored, and the follow setting turns it all off.

const ViewFocus = preload("res://addons/gdlink/editor/graph/view_focus.gd")

var _graph: GraphEdit
var _focus


func before_each():
	_graph = GraphEdit.new()
	_graph.size = Vector2(1200, 400)
	add_child_autofree(_graph)
	_focus = ViewFocus.new()
	_focus.setup(_graph, null)  # no EditorSettings: defaults (follow on, close-up after 6 rows), nothing persisted


func _brick(x: float, y: float) -> GraphNode:
	var b := GraphNode.new()
	b.position_offset = Vector2(x, y)
	b.size = Vector2(300, 100)
	_graph.add_child(b)
	return b


## The graph point drawn at the middle of the view (GraphEdit draws p at p * zoom - scroll_offset).
func _view_center() -> Vector2:
	return (_graph.scroll_offset + _graph.size * 0.5) / _graph.zoom


func test_small_graph_is_centred_on_every_add():
	var a := _brick(0, 0)
	await get_tree().process_frame  # GraphEdit updates its scroll range a frame later (the editor waits too)
	_focus.show_added([a])
	assert_almost_eq(_view_center(), Vector2(150, 50), Vector2(1, 1), "one brick: centred on it")
	var b := _brick(400, 0)
	await get_tree().process_frame
	_focus.show_added([b])
	assert_almost_eq(_view_center(), Vector2(350, 50), Vector2(1, 1), "two bricks: centred on both")
	var c := _brick(0, 150)
	await get_tree().process_frame
	_focus.show_added([c])
	assert_almost_eq(_view_center(), Vector2(350, 125), Vector2(1, 1), "a second row: centred vertically too")


func test_large_graph_zooms_to_the_new_row():
	_graph.zoom = 0.6
	var last: GraphNode
	for row in 8:
		for col in 3:
			last = _brick(col * 350, row * 150)  # a row fits the view at zoom 1
	await get_tree().process_frame
	_focus.show_added([last])
	assert_almost_eq(_graph.zoom, 1.0, 0.001, "close-up at a readable zoom")
	assert_almost_eq(_view_center().y, 7 * 150 + 50, 1.0, "the new brick's row is in the middle")


func test_view_is_remembered_per_graph():
	_brick(0, 0)
	_brick(400, 300)
	await get_tree().process_frame
	_focus.enter("scene_a::.")
	_graph.zoom = 0.8
	_graph.scroll_offset = Vector2(37, 11)
	_focus.leave()
	_focus.enter("scene_b::Player")  # another graph frames itself
	_focus.leave()
	_focus.enter("scene_a::.")
	assert_almost_eq(_graph.zoom, 0.8, 0.001, "zoom restored")
	assert_almost_eq(_graph.scroll_offset, Vector2(37, 11), Vector2(0.5, 0.5), "position restored")


func test_framing_keeps_bricks_clear_of_overlays():
	# The add-brick bar covers the top 40 px of the graph and the watermark the bottom 60 px.
	_focus.overlay_insets = func() -> Vector2: return Vector2(40, 60)
	var a := _brick(0, 0)
	await get_tree().process_frame
	_focus.show_added([a])
	var usable_center := Vector2(_graph.size.x * 0.5, 40 + (_graph.size.y - 100) * 0.5)
	var brick_center_on_screen := Vector2(150, 50) * _graph.zoom - _graph.scroll_offset
	assert_almost_eq(brick_center_on_screen, usable_center, Vector2(1, 1), "centred in the uncovered area")
	var top_on_screen := 0.0 * _graph.zoom - _graph.scroll_offset.y
	assert_gt(top_on_screen, 40.0, "the brick's top edge is below the bar")
