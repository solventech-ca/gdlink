@tool
extends RefCounted
## Where the graph view looks. Three rules, all passive (they only run when a graph is opened or bricks are added):
##   - Each graph remembers its own pan and zoom; opening it again returns to that view.
##   - Added bricks are framed: while the graph is small, the whole graph is centred (zoomed out only as far as needed).
##   - Once the graph is large (more rows than the "close-up" setting, or too big to read when fitted), the view
##     zooms to the new bricks' row instead, so their settings and their neighbours' stay readable.
## Editor Settings: gdlink/view/follow_added_bricks (on/off), gdlink/view/close_up_after_rows (0 = never).

const FOLLOW_SETTING := "gdlink/view/follow_added_bricks"
const ROWS_SETTING := "gdlink/view/close_up_after_rows"
const DEFAULT_ROWS := 6
const METADATA_SECTION := "gdlink"
const METADATA_KEY := "graph_views"
const MAX_REMEMBERED := 200
const MARGIN := 60.0          # graph units kept around a framed area
const MIN_READABLE_ZOOM := 0.5  # fitting the whole graph never zooms out further than this
const CLOSE_UP_ZOOM := 1.0      # zoom for a row close-up (a closer zoom the user chose is kept)
const NEIGHBOUR_REACH := 2000.0  # a close-up spans the bricks within this distance sideways (one State group)

var _graph: GraphEdit
var _settings: EditorSettings
var _views := {}       # graph key -> {"scroll": Vector2, "zoom": float}
var _key := ""         # graph shown now; "" while none, or while a graph is loading
var _applying := false
## Screen pixels at the top and bottom of the graph covered by overlays (the add-brick bar, the watermark). Framing
## keeps bricks out of them. Set by the editor; returns Vector2(top, bottom).
var overlay_insets: Callable = Callable()


func setup(graph: GraphEdit, settings: EditorSettings) -> void:
	_graph = graph
	_settings = settings
	if _settings:
		_register(FOLLOW_SETTING, true, TYPE_BOOL, PROPERTY_HINT_NONE, "")
		_register(ROWS_SETTING, DEFAULT_ROWS, TYPE_INT, PROPERTY_HINT_RANGE, "0,100,1")
		var saved = _settings.get_project_metadata(METADATA_SECTION, METADATA_KEY, {})
		if saved is Dictionary:
			_views = saved
	_graph.scroll_offset_changed.connect(func(_offset): _remember())


## The shown graph is about to change: keep its view and stop recording until the next one is shown.
func leave() -> void:
	_remember()
	_key = ""
	if _settings:
		while _views.size() > MAX_REMEMBERED:
			_views.erase(_views.keys()[0])
		_settings.set_project_metadata(METADATA_SECTION, METADATA_KEY, _views)


## A graph finished loading and laying out: return to its remembered view, or frame it the first time.
func enter(key: String) -> void:
	_key = ""
	var view = _views.get(key)
	if view is Dictionary:
		_apply(float(view.get("zoom", 1.0)), view.get("scroll", Vector2.ZERO))
	else:
		_frame(_bricks(), [])
	_key = key


## Bricks were added (menu, paste, preset): bring them into view by the rules above.
func show_added(added: Array) -> void:
	if _settings and not bool(_settings.get_setting(FOLLOW_SETTING)):
		return
	var shown := added.filter(func(b): return is_instance_valid(b) and b.visible)
	if not shown.is_empty():
		_frame(_bricks(), shown)


func _frame(all: Array, focus: Array) -> void:
	if all.is_empty() or _graph.size.x <= 0.0 or _graph.size.y <= 0.0:
		return
	var whole := _bounds(all).grow(MARGIN)
	var rows_limit: int = int(_settings.get_setting(ROWS_SETTING)) if _settings else DEFAULT_ROWS
	var too_many_rows := rows_limit > 0 and _row_count(all) > rows_limit
	if not too_many_rows and _fit_zoom(whole) >= MIN_READABLE_ZOOM:
		_apply(minf(_graph.zoom, _fit_zoom(whole)), _center_scroll(whole, minf(_graph.zoom, _fit_zoom(whole))))
		return
	# Close-up: the focused bricks' row (or the top row when opening a graph), with its neighbours across the columns.
	var anchor := _bounds(focus) if not focus.is_empty() else Rect2(whole.position, Vector2(whole.size.x, 1.0))
	var band := anchor
	for b in all:
		var r := Rect2(b.position_offset, b.size)
		if r.position.y < anchor.end.y and r.end.y > anchor.position.y \
				and absf(r.get_center().x - anchor.get_center().x) <= NEIGHBOUR_REACH:
			band = band.merge(r)
	band = band.grow(MARGIN)
	var zoom := minf(maxf(_graph.zoom, CLOSE_UP_ZOOM), _fit_zoom(band))
	var scroll := _center_scroll(band, zoom)
	if focus.is_empty():
		scroll.y = band.position.y * zoom - _insets().x  # opening a large graph: start at its top row, below the bar
	_apply(zoom, scroll)


func _apply(zoom: float, scroll: Vector2) -> void:
	_applying = true
	_graph.zoom = clampf(zoom, _graph.zoom_min, _graph.zoom_max)
	_graph.scroll_offset = scroll
	_applying = false
	_remember()


func _remember() -> void:
	if _key != "" and not _applying and _graph:
		_views[_key] = {"scroll": _graph.scroll_offset, "zoom": _graph.zoom}


## The part of the graph not covered by overlays, in screen pixels of the graph.
func _usable() -> Rect2:
	var insets := _insets()
	return Rect2(0.0, insets.x, _graph.size.x, maxf(_graph.size.y - insets.x - insets.y, 1.0))


func _insets() -> Vector2:
	var v = overlay_insets.call() if overlay_insets.is_valid() else Vector2.ZERO
	return v if v is Vector2 else Vector2.ZERO


## GraphEdit draws a graph point p at p * zoom - scroll_offset; centre `rect` in the usable area.
func _center_scroll(rect: Rect2, zoom: float) -> Vector2:
	return rect.get_center() * zoom - _usable().get_center()


func _fit_zoom(rect: Rect2) -> float:
	var usable := _usable()
	return minf(usable.size.x / maxf(rect.size.x, 1.0), usable.size.y / maxf(rect.size.y, 1.0))


func _bricks() -> Array:
	return _graph.get_children().filter(func(c): return c is GraphNode and c.visible)


func _bounds(bricks: Array) -> Rect2:
	var r := Rect2(bricks[0].position_offset, bricks[0].size)
	for b in bricks:
		r = r.merge(Rect2(b.position_offset, b.size))
	return r


## Rows = the tallest column (bricks sharing an x position).
func _row_count(bricks: Array) -> int:
	var columns := {}
	for b in bricks:
		var x := roundi(b.position_offset.x)
		columns[x] = int(columns.get(x, 0)) + 1
	return columns.values().max() if not columns.is_empty() else 0


func _register(name: String, default_value, type: int, hint: int, hint_string: String) -> void:
	if not _settings.has_setting(name):
		_settings.set_setting(name, default_value)
	_settings.set_initial_value(name, default_value, false)
	_settings.add_property_info({"name": name, "type": type, "hint": hint, "hint_string": hint_string})
