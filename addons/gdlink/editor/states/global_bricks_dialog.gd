@tool
extends RefCounted
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")
const GlobalBricks = preload("res://addons/gdlink/editor/states/global_bricks.gd")

## The Global choice a brick's Global button opens: the Global checkbox, "All States", one checkbox per State (by
## name), and the chain it will link. Apply turns the choice into one graph edit (GlobalBricks) and one undo step.
## Also keeps a Global copy's siblings in step when its settings change (sync_siblings).

var _e  # the LogicBricksEditor
var _syncing := false
var _following := false

func _init(editor) -> void:
	_e = editor

func _state_names() -> Dictionary:
	var node = _e._editing_node
	var names = node.get_meta("state_names", {}) if node and is_instance_valid(node) else {}
	return names if names is Dictionary else {}

func _named_states() -> Array:
	var out := []
	for k in _state_names().keys():
		if str(k).is_valid_int():
			out.append(int(str(k)))
	return out

func _state_label(state: int) -> String:
	var names := _state_names()
	var n := str(names.get(state, names.get(str(state), ""))).strip_edges()
	return "%d" % state if n.is_empty() else "%d  %s" % [state, n]

func _brick_label(rec: Dictionary) -> String:
	var t := str(rec.get("brick_type", ""))
	var n := str(rec.get("brick_name", "")).strip_edges()
	return t if n.is_empty() else "%s - %s" % [t, n]

## Open the Global choice for brick, under the mouse.
func open(brick: BrickNode) -> void:
	if not is_instance_valid(brick):
		return
	var snap: Dictionary = _e.history._serialize_graph_state()
	var key := String(brick.name)
	if not snap.has(key):
		return
	var is_global := not brick.global_group.is_empty()
	var current: Array = GlobalBricks.group_states(snap,
			brick.global_group.group) if is_global else GlobalBricks.states_of(GlobalBricks.mask_of(snap[key]))
	var shown: Array = GlobalBricks.states_in_use(snap, _named_states())
	var next_free := 0
	while next_free in shown and next_free < GlobalBricks.STATE_COUNT - 1:
		next_free += 1
	if not next_free in shown:
		shown.append(next_free)  # one empty State to extend into
	shown.sort()
	var chain: Array = GlobalBricks.chain(snap, key)

	var popup := PopupPanel.new()
	popup.name = "GlobalBricksPopup"
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 6)
	popup.add_child(box)

	var global_cb := CheckBox.new()
	global_cb.text = "Global"
	global_cb.button_pressed = true
	global_cb.tooltip_text = "Linked copies of this chain, one in each ticked State, sharing every setting."
	box.add_child(global_cb)

	var chain_label := Label.new()
	var labels := chain.map(func(b): return _brick_label(snap[b]))
	chain_label.text = "Links %d brick%s: %s" % [chain.size(), "" if chain.size() == 1 else "s", ", ".join(labels)]
	chain_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	chain_label.custom_minimum_size.x = 320
	box.add_child(chain_label)
	# A chain that is not Global yet: each of its bricks can be left out (it stays where it is, wired to one copy).
	var member_cbs := {}
	var members_box := VBoxContainer.new()
	members_box.name = "GlobalMembers"
	if not is_global and chain.size() > 1:
		chain_label.text = "Links these bricks:"
		for b in chain:
			var cb := CheckBox.new()
			cb.text = _brick_label(snap[b])
			cb.button_pressed = true
			cb.disabled = b == key
			cb.tooltip_text = ("The brick you opened this from is always linked."
					if b == key else "Untick to leave this brick out of the group.")
			members_box.add_child(cb)
			member_cbs[b] = cb
	box.add_child(members_box)
	var problems_label := Label.new()
	problems_label.name = "GlobalProblems"
	problems_label.add_theme_color_override("font_color", Color(1.0, 0.75, 0.3))
	problems_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	problems_label.custom_minimum_size.x = 320
	var problems := GlobalBricks.problems(snap).filter(func(p): return is_global)
	problems_label.text = "\n".join(problems)
	problems_label.visible = not problems.is_empty()
	box.add_child(problems_label)

	var all_cb := CheckBox.new()
	all_cb.text = "All States (also States added later)"
	all_cb.button_pressed = is_global and bool(brick.global_group.get("all", false))
	box.add_child(all_cb)

	var grid := GridContainer.new()
	grid.columns = 2
	box.add_child(grid)
	var state_cbs := {}
	for s in shown:
		var cb := CheckBox.new()
		cb.text = _state_label(s)
		cb.button_pressed = s in current
		grid.add_child(cb)
		state_cbs[s] = cb

	var leave_box := VBoxContainer.new()
	var keep_all := CheckBox.new()
	keep_all.text = "Keep every copy, unlinked"
	var keep_one := CheckBox.new()
	keep_one.text = "Keep only this State's copy"
	var group := ButtonGroup.new()
	keep_all.button_group = group
	keep_one.button_group = group
	keep_all.button_pressed = true
	leave_box.add_child(keep_all)
	leave_box.add_child(keep_one)
	leave_box.visible = false
	box.add_child(leave_box)

	var error := Label.new()
	error.add_theme_color_override("font_color", Color(1.0, 0.5, 0.45))
	error.visible = false
	box.add_child(error)

	var apply := Button.new()
	apply.text = "Apply"
	box.add_child(apply)

	var refresh := func() -> void:
		var on := global_cb.button_pressed
		all_cb.disabled = not on
		for s in state_cbs:
			state_cbs[s].disabled = not on or all_cb.button_pressed
			if all_cb.button_pressed and on:
				state_cbs[s].button_pressed = s in GlobalBricks.states_in_use(snap, _named_states())
		chain_label.visible = on
		members_box.visible = on
		leave_box.visible = is_global and not on
	global_cb.toggled.connect(func(_p): refresh.call())
	all_cb.toggled.connect(func(_p): refresh.call())
	refresh.call()

	apply.pressed.connect(func():
		var targets := []
		for s in state_cbs:
			if state_cbs[s].button_pressed:
				targets.append(s)
		if global_cb.button_pressed and targets.is_empty() and not all_cb.button_pressed:
			error.text = "Tick at least one State."
			error.visible = true
			return
		popup.hide()
		if not global_cb.button_pressed:
			if is_global:
				apply_local(key, keep_all.button_pressed)
			return
		var chosen := []
		for b in member_cbs:
			if member_cbs[b].button_pressed:
				chosen.append(b)
		apply_states(key, targets, all_cb.button_pressed, chosen)
	)
	popup.popup_hide.connect(popup.queue_free)
	popup.wrap_controls = true  # a PopupPanel does not size itself to its content otherwise (opened at 0x0)
	_e.add_child(popup)
	popup.reset_size()
	popup.popup(Rect2i(DisplayServer.mouse_get_position(), popup.size))

## Make key's chain Global in targets (or change its group's States). One undo step. chosen: the chain's bricks to link
## (empty: the whole chain).
func apply_states(key: String, targets: Array, all_states: bool, chosen: Array = []) -> void:
	_e._flush_property_debounce()
	var before: Dictionary = _e.history._serialize_graph_state()
	var after: Dictionary = GlobalBricks.set_states(before, key, targets if not targets.is_empty() else [0], all_states,
			GlobalBricks.namer(before), chosen)
	if all_states:
		after = GlobalBricks.sync_all_groups(after, _named_states())
	_apply(before, after, "Global: %s" % ", ".join(GlobalBricks.group_states(after,
			after[key].global.group).map(func(s): return _state_label(s))) if after.has(key) else "Global")

## Leave key's group (keep_others: every copy stays, unlinked; else only key's State's copies stay). One undo step.
func apply_local(key: String, keep_others: bool) -> void:
	_e._flush_property_debounce()
	var before: Dictionary = _e.history._serialize_graph_state()
	_apply(before, GlobalBricks.make_local(before, key, keep_others), "Make local")

## An ordinary graph edit was just made (state_before: the graph before it): carry it to the Global groups it touched,
## before the edit's undo step is recorded (GlobalBricks.follow_edit).
func follow(state_before: Dictionary) -> void:
	if _following or state_before.is_empty():
		return
	var now: Dictionary = _e.history._serialize_graph_state()
	var after: Dictionary = GlobalBricks.follow_edit(state_before, now, _named_states())
	if after == now:
		return
	_following = true
	_e.history._apply_graph_state(after)
	_following = false
	if _e.state_lanes:
		_e.state_lanes._update_state_panel_dots()

func _apply(before: Dictionary, after: Dictionary, label: String) -> void:
	if after == before:
		return
	_e.history._apply_graph_state(after)
	_e.history._record_edit_undo_delta(label, before, after)
	if _e.state_lanes:
		_e.state_lanes._update_state_panel_dots()

## A Global copy's settings changed: give its siblings the same settings (not their State). No undo step of its own:
## the property edit's step covers the siblings, since it snapshots the whole graph.
func sync_siblings(brick: BrickNode) -> void:
	if _syncing or not is_instance_valid(brick) or brick.global_group.is_empty():
		return
	_syncing = true
	for child in _e.graph_edit.get_children():
		if not child is BrickNode or child == brick or child.global_group.is_empty():
			continue
		if child.global_group.get("group", "") != brick.global_group.get("group", "") \
				or child.global_group.get("member", "") != brick.global_group.get("member", ""):
			continue
		var props: Dictionary = brick.properties.duplicate(true)
		props["state_mask"] = child.properties.get("state_mask", 1)
		var changed: bool = props != child.properties
		child.properties = props
		child.debug_verbose = brick.debug_verbose
		child.enabled = brick.enabled
		child.brick_type = brick.brick_type
		var enable_cb = child.find_child("EnableCheckbox", true, false)
		if enable_cb is CheckBox:
			enable_cb.set_pressed_no_signal(brick.enabled)
		if child.brick_name != brick.brick_name:
			child.brick_name = brick.brick_name
			child.title = brick.title
			var name_edit = child.find_child("BrickNameEdit", true, false)
			if name_edit is LineEdit:
				name_edit.text = brick.brick_name
		if changed:
			_e.brick_factory.update_brick_controls(child)
	_syncing = false
