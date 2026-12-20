@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## Global bricks through a real editor: the header button opens the choice, Apply makes linked copies in one undo
## step, an edit to one copy reaches its siblings, and save / reload keeps the group.

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")
const GlobalBricks = preload("res://addons/gdlink/editor/states/global_bricks.gd")

var _editor
var _host: Node2D

func _brick(id: String, kind: String, category: String, x: float, mask := 1) -> Dictionary:
	return {"name": StringName(id), "brick_name": id, "brick_type": kind, "category": category, "dimension": "2D",
		"position": Vector2(x, 100.0), "size": Vector2(520.0, 48.0), "properties": {"state_mask": mask},
		"enabled": true, "expanded": false, "user_hidden": false, "brick_color": null}

func before_each():
	_host = Node2D.new()
	_host.name = "GlobalHost"
	add_child(_host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	_host.add_child(rt)
	_host.set_meta("state_names", {0: "Walk", 1: "Menu"})
	PersistenceManager.new().save_bricks(_host, [_brick("a", "Always", "Listener", 0.0), _brick("g", "AND", "Gate", 670.0),
		_brick("p", "PRINT", "Executor", 1340.0), _brick("m", "Always", "Listener", 0.0, 2)],
		[{"from_brick": &"a", "from_port": 0, "to_brick": &"g", "to_port": 0},
		{"from_brick": &"g", "from_port": 0, "to_brick": &"p", "to_port": 0}], "in_place")
	_editor = LogicBricksEditor.new()
	add_child(_editor)
	_editor.set_selected_object(_host)
	for frame in range(20):
		await get_tree().process_frame

func after_each():
	for c in _editor.get_children():
		if c is PopupPanel:
			c.queue_free()
	_editor.queue_free()
	_host.queue_free()
	await get_tree().process_frame

func _node(n: String) -> BrickNode:
	return _editor.graph_edit.get_node_or_null(n)

func _bricks_in_state(state: int) -> Array:
	return _editor.graph_edit.get_children().filter(func(c): return c is BrickNode and int(c.properties.get("state_mask", 1)) == 1 << state)

func test_every_brick_has_a_global_button():
	var b = _node("p").find_child("GlobalButton", true, false)
	assert_not_null(b, "the header has a Global button")
	assert_eq(b.text, "Global")

func test_the_global_button_opens_the_choice():
	var b: Button = _node("p").find_child("GlobalButton", true, false)
	b.pressed.emit()
	for frame in range(3):
		await get_tree().process_frame
	var popups: Array = _editor.get_children().filter(func(c): return c is PopupPanel and c.name.begins_with("GlobalBricksPopup"))
	assert_eq(popups.size(), 1, "one Global choice is open")
	if popups.size() == 1:
		var p: PopupPanel = popups[0]
		assert_true(p.visible, "and shown")
		assert_gt(p.size.x, 100, "with room for its content")
		assert_gt(p.size.y, 100)
		var texts := []
		var todo: Array = [p]
		while not todo.is_empty():
			var n = todo.pop_back()
			if n is Button or n is Label:
				texts.append(n.text)
			todo.append_array(n.get_children())
		assert_has(texts, "Global")
		assert_has(texts, "0  Walk", "States are listed by name")
		assert_has(texts, "1  Menu")
		assert_has(texts, "Links these bricks:", "the chain is listed brick by brick")
		assert_has(texts, "AND - g", "each brick can be left out: %s" % [texts])
		assert_has(texts, "Always - a")

func test_apply_makes_linked_copies_in_one_undo_step():
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	assert_eq(_bricks_in_state(0).size(), 3, "Walk keeps its chain")
	assert_eq(_bricks_in_state(1).size(), 4, "Menu gets a copy of the chain next to its own brick")
	for c in _bricks_in_state(1):
		if c.name != &"m":
			assert_false(c.global_group.is_empty(), "%s is a Global copy" % c.name)
			assert_eq(c.find_child("GlobalButton", true, false).tooltip_text.begins_with("Global:"), true, "its button shows it is Global")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")
	var snap: Dictionary = _editor.history._serialize_graph_state()
	for e in snap["_connections"]:
		assert_eq(GlobalBricks.mask_of(snap[e.from]), GlobalBricks.mask_of(snap[e.to]), "no wire crosses a State")
	assert_eq(snap["_connections"].size(), 4)

func test_an_edit_reaches_the_siblings():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	var copy: BrickNode = null
	for c in _bricks_in_state(1):
		if c.global_group.get("member", "") == "p":
			copy = c
	assert_not_null(copy)
	var props: Dictionary = _node("p").properties.duplicate(true)
	props["message"] = "hello from Walk"
	_node("p").properties = props
	_editor._on_property_changed(_node("p"))
	assert_eq(copy.properties.get("message", ""), "hello from Walk", "the Menu copy has the same setting")
	assert_eq(int(copy.properties.state_mask), 2, "and keeps its own State")

func test_save_and_reload_keep_the_group():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	_editor.loader.save_bricks()
	var stored: Dictionary = PersistenceManager.read_graph(_host)
	var globals := (stored.get("bricks", []) as Array).filter(func(b): return not (b.get("global", {}) as Dictionary).is_empty())
	assert_eq(globals.size(), 6, "the six copies are saved as Global")
	_editor.set_selected_object(null)
	await get_tree().process_frame
	_editor.set_selected_object(_host)
	for frame in range(10):
		await get_tree().process_frame
	var reloaded: Array = _editor.graph_edit.get_children().filter(func(c): return c is BrickNode and not c.global_group.is_empty())
	assert_eq(reloaded.size(), 6, "reload rebuilds them as Global copies")

func test_undo_removes_the_copies():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	_editor.history._perform_undo()
	await get_tree().process_frame
	assert_eq(_bricks_in_state(1).size(), 1, "only Menu's own brick is left")
	assert_true(_node("p").global_group.is_empty(), "p is not Global any more")

func _copy_of(member: String, state: int) -> BrickNode:
	for c in _bricks_in_state(state):
		if c.global_group.get("member", "") == member:
			return c
	return null

## Wires of the graph, shown or not (the editor caches the wires of bricks in States that are not shown).
func _has_wire(a: String, b: String) -> bool:
	for c in _editor.history._serialize_graph_state()["_connections"]:
		if String(c.from) == a and String(c.to) == b:
			return true
	return false

## Show States 0 and 1 together, as a user does before wiring bricks of both.
func _show_both_states() -> void:
	for frame in range(3):
		await get_tree().process_frame  # refreshes the edit queued run first, as they do before a user's next click
	_editor.state_panel.visible_mask = 3
	_editor.state_panel.visible_states_changed.emit(3)
	for frame in range(3):
		await get_tree().process_frame

func test_unwiring_one_copy_unwires_every_state_in_one_undo_step():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await _show_both_states()
	var g1 := _copy_of("g", 1)
	var p1 := _copy_of("p", 1)
	assert_true(_has_wire(String(g1.name), String(p1.name)))
	var steps_before: int = _editor.current_undo_manager.get_history_size()
	_editor.edits.disconnect_bricks(String(g1.name), 0, String(p1.name), 0)
	await get_tree().process_frame
	assert_false(_has_wire("g", "p"), "Walk loses the same wire")
	assert_eq(_editor.current_undo_manager.get_history_size(), steps_before + 1, "one undo step")
	_editor.history._perform_undo()
	await get_tree().process_frame
	assert_true(_has_wire("g", "p"), "undo puts back both wires")
	assert_true(_has_wire(String(_copy_of("g", 1).name), String(_copy_of("p", 1).name)))

func test_a_wire_to_a_local_brick_is_not_repeated():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await _show_both_states()
	var g1 := _copy_of("g", 1)
	_editor.edits.connect_bricks("m", 0, String(g1.name), 0)
	await get_tree().process_frame
	assert_true(_has_wire("m", String(_copy_of("g", 1).name)), "Menu's own listener drives Menu's gate")
	assert_eq(_editor.history._serialize_graph_state()["_connections"].size(), 5, "and nothing else is added")

func test_removing_a_copy_from_its_state_takes_the_group_out_of_that_state():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	_editor.state_panel.set_active_edit_state(1)
	_editor._clear_edit_selection("bricks")
	var p1 := _copy_of("p", 1)
	p1.selected = true
	_editor.edits.modify_selected_bricks_state("REMOVE")
	await get_tree().process_frame
	assert_eq(_bricks_in_state(1).map(func(c): return String(c.name)), ["m"], "Menu keeps only its own brick")
	assert_eq(_bricks_in_state(0).size(), 3, "Walk keeps the chain")

func test_colour_reaches_the_siblings():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	_editor._clear_edit_selection("bricks")
	_node("p").selected = true
	_editor.selected_bricks.clear()
	_editor.selected_bricks.append(_node("p"))
	_editor.edits.apply_color_to_selection(Color(1, 0.5, 0))
	await get_tree().process_frame
	var p1 := _copy_of("p", 1)
	assert_true(p1.brick_color is Color and p1.brick_color.is_equal_approx(Color(1, 0.5, 0)), "the Menu copy has the colour: %s" % [p1.brick_color])

func test_a_pulse_from_the_running_game_shows_on_the_copy_in_the_games_state():
	_editor.global_bricks.apply_states("p", [0, 1], false)
	await get_tree().process_frame
	var p1 := _copy_of("p", 1)
	assert_eq(_editor.visual_debug._shown_brick_id("p", {"state_mask": 2}), String(p1.name), "State 1: the Menu copy")
	assert_eq(_editor.visual_debug._shown_brick_id("p", {"state_mask": 1}), "p", "State 0: the Walk copy")
	assert_eq(_editor.visual_debug._shown_brick_id("m", {"state_mask": 1}), "m", "a local brick is shown as it is")
