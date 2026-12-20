extends GutTest

## Global bricks, corner cases: which bricks a chain takes, wires when a State is dropped, and how ordinary editor edits
## on one copy (wiring, State changes, colour, on/off, name) follow through to the group (GlobalBricks.follow_edit),
## plus the consistency check (GlobalBricks.problems). Spec: _agent_sync/designs/STATE_GLOBAL_DESIGN_2026-12-11.md.

const GlobalBricks = preload("res://addons/gdlink/editor/states/global_bricks.gd")

var _n := 0

func _rec(category: String, brick_type: String, mask: int, props := {}) -> Dictionary:
	var p: Dictionary = props.duplicate(true)
	p["state_mask"] = mask
	return {"position_offset": Vector2(0, 10 * _n), "properties": p, "state_mask": mask, "brick_type": brick_type,
		"brick_category": category, "category": category, "brick_name": "", "enabled": true, "expanded": false,
		"user_hidden": false, "brick_color": null, "debug_verbose": false}

func _edge(a: String, b: String, to_port := 0) -> Dictionary:
	return {"from": a, "from_port": 0, "to": b, "to_port": to_port}

func _new_name() -> String:
	_n += 1
	return "copy_%d" % _n

func before_each():
	_n = 0

func _bricks(snap: Dictionary) -> Array:
	return snap.keys().filter(func(k): return not String(k).begins_with("_"))

func _in_state(snap: Dictionary, state: int) -> Array:
	return _bricks(snap).filter(func(k): return GlobalBricks.mask_of(snap[k]) == 1 << state)

func _of_type(snap: Dictionary, state: int, brick_type: String) -> String:
	var hits := _in_state(snap, state).filter(func(k): return snap[k].brick_type == brick_type)
	return hits[0] if hits.size() == 1 else ""

func _has_edge(snap: Dictionary, a: String, b: String) -> bool:
	for e in snap["_connections"]:
		if e.from == a and e.to == b:
			return true
	return false

func _cross(snap: Dictionary) -> Array:
	return (snap["_connections"] as Array).filter(func(e): return GlobalBricks.mask_of(snap[e.from]) & GlobalBricks.mask_of(snap[e.to]) == 0)

## Keyboard -> AND -> Motion2D in State 0, made Global in States 0 and 1.
func _jump_global() -> Dictionary:
	var snap := {
		"key": _rec("Listener", "Keyboard", 1, {"key": "Space"}),
		"and": _rec("Gate", "AND", 1),
		"jump": _rec("Executor", "Motion2D", 1),
		"_connections": [_edge("key", "and"), _edge("and", "jump")],
	}
	return GlobalBricks.set_states(snap, "jump", [0, 1], false, _new_name)

# ---- which bricks a chain takes -------------------------------------------------------------------------------------

## An Always listener in every State feeds two unrelated chains of State 0: it is a shared input, not a link between them.
func test_a_brick_in_every_state_does_not_join_two_chains():
	var snap := {
		"always": _rec("Listener", "Always", 15),
		"and_a": _rec("Gate", "AND", 1), "print_a": _rec("Executor", "PRINT", 1),
		"and_b": _rec("Gate", "AND", 1), "print_b": _rec("Executor", "PRINT", 1),
		"_connections": [_edge("always", "and_a"), _edge("and_a", "print_a"), _edge("always", "and_b"), _edge("and_b", "print_b")],
	}
	var c: Array = GlobalBricks.chain(snap, "print_a")
	c.sort()
	assert_eq(c, ["and_a", "print_a"])

## The bricks of the chain can be chosen: an unticked brick stays where it is and its wires go to one copy.
func test_chosen_members_only():
	var snap := {
		"key": _rec("Listener", "Keyboard", 1), "and": _rec("Gate", "AND", 1), "jump": _rec("Executor", "Motion2D", 1),
		"_connections": [_edge("key", "and"), _edge("and", "jump")],
	}
	var out: Dictionary = GlobalBricks.set_states(snap, "jump", [0, 1], false, _new_name, ["and", "jump"])
	assert_false(GlobalBricks.is_global(out["key"]), "the unticked listener is not linked")
	assert_eq(_in_state(out, 1).size(), 2, "State 1 gets the gate and the executor only")
	assert_true(_has_edge(out, "key", "and"), "the listener still drives its own State's gate")
	assert_eq(_cross(out), [], "and nothing in another State")

## Dropping a State from one group must not rewire a neighbouring group's copy across States.
func test_dropping_a_state_leaves_no_wire_across_states():
	var snap := {
		"a": _rec("Gate", "AND", 1), "a1": _rec("Gate", "AND", 2),
		"b": _rec("Executor", "PRINT", 1), "b1": _rec("Executor", "PRINT", 2),
		"_connections": [_edge("a", "b"), _edge("a1", "b1")],
	}
	for k in ["a", "a1"]:
		snap[k]["global"] = {"group": "ga", "member": "a", "all": false}
	for k in ["b", "b1"]:
		snap[k]["global"] = {"group": "gb", "member": "b", "all": false}
	assert_eq(GlobalBricks.problems(snap), [], "two consistent groups, each State's a drives that State's b")
	var out: Dictionary = GlobalBricks.set_states(snap, "a", [0], false, _new_name)
	assert_false(out.has("a1"))
	assert_eq(_cross(out), [], "b's State 2 copy is not rewired to a in State 1")
	assert_eq(out["_connections"].size(), 1)

# ---- edits on one copy follow through to the group ------------------------------------------------------------------

func test_without_global_bricks_an_edit_is_left_alone():
	var before := {"a": _rec("Gate", "AND", 1), "_connections": []}
	var now := before.duplicate(true)
	now["a"].properties["state_mask"] = 2
	now["a"]["state_mask"] = 2
	assert_eq(GlobalBricks.follow_edit(before, now, []), now)

## Two Global groups (a listener and the jump chain) wired together in one State are wired in every State both are in.
func test_a_wire_added_between_copies_is_added_in_every_state():
	var before := _jump_global()
	before["key2"] = _rec("Listener", "Keyboard", 1, {"key": "W"})
	before = GlobalBricks.set_states(before, "key2", [0, 1], false, _new_name)
	var now := before.duplicate(true)
	var key2_1: String = _bricks(now).filter(func(k): return GlobalBricks.mask_of(now[k]) == 2 and now[k].properties.get("key", "") == "W")[0]
	var and_1 := _of_type(now, 1, "AND")
	now["_connections"].append({"from": key2_1, "from_port": 0, "to": and_1, "to_port": 1})
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	var port1 := (out["_connections"] as Array).filter(func(e): return e.to_port == 1)
	assert_eq(port1.size(), 2, "the new wire is in State 0 too")
	assert_eq(_cross(out), [])

func test_a_wire_removed_between_copies_is_removed_in_every_state():
	var before := _jump_global()
	var now := before.duplicate(true)
	now["_connections"] = (now["_connections"] as Array).filter(func(e): return not (e.from == "and" and e.to == "jump"))
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_false(_has_edge(out, _of_type(out, 1, "AND"), _of_type(out, 1, "Motion2D")), "State 1 loses the same wire")
	assert_eq(out["_connections"].size(), 2, "the two listener wires stay")

func test_a_wire_from_a_copy_to_a_local_brick_stays_local():
	var before := _jump_global()
	before["log"] = _rec("Executor", "PRINT", 1)
	var now := before.duplicate(true)
	now["_connections"].append(_edge("and", "log"))
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(out["_connections"].size(), 5, "only the one new wire")
	assert_false(GlobalBricks.is_global(out["log"]))

func test_adding_a_state_to_a_copy_adds_the_state_to_the_group():
	var before := _jump_global()
	var now := before.duplicate(true)
	now["jump"].properties["state_mask"] = 1 | 4
	now["jump"]["state_mask"] = 1 | 4
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(GlobalBricks.group_states(out, out["jump"].global.group), [0, 1, 2])
	assert_eq(_in_state(out, 2).size(), 3, "the whole chain is copied into State 2")
	for k in _bricks(out):
		assert_eq(GlobalBricks.states_of(GlobalBricks.mask_of(out[k])).size(), 1, "%s has one State" % k)
	assert_eq(_cross(out), [])

func test_assigning_a_copy_to_another_state_moves_the_group_from_its_state():
	var before := _jump_global()
	var now := before.duplicate(true)
	var jump_1 := _of_type(now, 1, "Motion2D")
	now[jump_1].properties["state_mask"] = 8
	now[jump_1]["state_mask"] = 8
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(GlobalBricks.group_states(out, out["jump"].global.group), [0, 3])
	assert_eq(_in_state(out, 1), [], "State 1 is left empty")
	assert_eq(_in_state(out, 3).size(), 3)
	assert_eq(_cross(out), [])

func test_removing_a_copy_from_its_state_removes_the_state_from_the_group():
	var before := _jump_global()
	var now := before.duplicate(true)
	var jump_1 := _of_type(now, 1, "Motion2D")
	now[jump_1].properties["state_mask"] = 0  # the editor's Remove State on a Global copy
	now[jump_1]["state_mask"] = 0
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(_in_state(out, 1), [])
	assert_eq(_in_state(out, 0).size(), 3, "State 0 keeps the chain")
	assert_eq(out["_connections"].size(), 2)

func test_removing_the_last_state_of_a_group_leaves_local_bricks_in_state_0():
	var before := _jump_global()
	before = GlobalBricks.set_states(before, "jump", [1], false, _new_name)
	var now := before.duplicate(true)
	var jump_1 := _of_type(now, 1, "Motion2D")
	now[jump_1].properties["state_mask"] = 0
	now[jump_1]["state_mask"] = 0
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(_bricks(out).size(), 3, "nothing is deleted")
	for k in _bricks(out):
		assert_false(GlobalBricks.is_global(out[k]), "%s is local" % k)
	assert_eq(GlobalBricks.mask_of(out[jump_1]), 1, "the brick in no State goes to State 0, as a local brick would")

func test_colour_on_off_and_name_reach_the_siblings():
	var before := _jump_global()
	var now := before.duplicate(true)
	now["jump"]["brick_color"] = "ff8800"
	now["jump"]["enabled"] = false
	now["jump"]["brick_name"] = "Jump"
	now["jump"].properties["speed"] = 3.0
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	var jump_1 := _of_type(out, 1, "Motion2D")
	assert_eq(out[jump_1].brick_color, "ff8800")
	assert_false(out[jump_1].enabled)
	assert_eq(out[jump_1].brick_name, "Jump")
	assert_eq(out[jump_1].properties.get("speed"), 3.0)
	assert_eq(GlobalBricks.mask_of(out[jump_1]), 2, "the sibling keeps its own State")

func test_all_states_follows_a_new_state_in_use():
	var before := GlobalBricks.set_states({"a": _rec("Gate", "AND", 1), "m": _rec("Listener", "Always", 1), "_connections": []},
		"a", [0], true, _new_name, ["a"])
	var now := before.duplicate(true)
	now["m"].properties["state_mask"] = 1 | 16
	now["m"]["state_mask"] = 1 | 16
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(GlobalBricks.group_states(out, out["a"].global.group), [0, 4], "the All group is now in State 4 too")

func test_all_states_does_not_undo_a_deleted_copy_while_states_in_use_stay_the_same():
	var before := GlobalBricks.set_states({"a": _rec("Gate", "AND", 1), "m": _rec("Listener", "Always", 3), "_connections": []},
		"a", [0, 1], true, _new_name, ["a"])
	var now := before.duplicate(true)
	now.erase(_of_type(now, 1, "AND"))
	var out: Dictionary = GlobalBricks.follow_edit(before, now, [])
	assert_eq(_of_type(out, 1, "AND"), "", "the delete stands")
	assert_eq(_bricks(out).size(), 2, "the State 0 copy and m")

# ---- consistency check ----------------------------------------------------------------------------------------------

func test_a_consistent_group_has_no_problems():
	assert_eq(GlobalBricks.problems(_jump_global()), [])

func test_problems_name_broken_groups():
	var snap := _jump_global()
	var jump_1 := _of_type(snap, 1, "Motion2D")
	snap[jump_1].properties["speed"] = 9.0
	var p: Array = GlobalBricks.problems(snap)
	assert_eq(p.size(), 1, str(p))
	assert_string_contains(p[0], "settings differ")
	snap = _jump_global()
	snap["jump"].properties["state_mask"] = 3
	snap["jump"]["state_mask"] = 3
	p = GlobalBricks.problems(snap)
	assert_true(p.any(func(t): return "more than one State" in t), str(p))
	assert_true(p.any(func(t): return "two copies" in t), str(p))

# ---- copies that cannot run -----------------------------------------------------------------------------------------

## A gate in States 0 and 1 drives an executor of State 0 only: its State 1 copy would drive nothing. Dropping such
## copies (and an executor copy nothing drives) leaves exactly the bricks that can run; listener copies always stay.
func test_prune_drops_copies_that_cannot_run_in_their_state():
	var snap := {
		"key": _rec("Listener", "Keyboard", 3), "gate": _rec("Gate", "AND", 3), "walk": _rec("Executor", "PRINT", 1),
		"_connections": [_edge("key", "gate"), _edge("gate", "walk")],
	}
	var out: Dictionary = GlobalBricks.set_states(snap, "gate", [0, 1], false, _new_name)
	assert_true(_of_type(out, 1, "AND") != "", "Global makes the State 1 gate copy")
	var pruned: Dictionary = GlobalBricks.prune_dead_copies(out)
	assert_eq(_of_type(pruned, 1, "AND"), "", "it drives nothing there, so it goes")
	assert_ne(_of_type(pruned, 1, "Keyboard"), "", "the listener copy stays")
	assert_true(pruned.has("gate") and pruned.has("walk"))
	for e in pruned["_connections"]:
		assert_true(pruned.has(e.from) and pruned.has(e.to), "no wire to a dropped copy")

func test_prune_keeps_local_bricks_and_live_copies():
	var out: Dictionary = GlobalBricks.set_states(_jump_global(), "jump", [0, 1], false, _new_name)
	out["lonely"] = _rec("Gate", "AND", 1)
	assert_eq(GlobalBricks.prune_dead_copies(out), out, "every copy is wired; a local gate is not touched")

## Deleting one copy deletes that copy and its own wires. The wires of the group's other copies stay: a wire lost
## because its brick was deleted is not a disconnect (a reported case: the Walk wire went with the Air copy).
func test_deleting_one_copy_keeps_the_other_copies_wires():
	var g := {"group": "pair", "all": false}
	var before := {
		"source": _rec("Listener", "Keyboard", 1), "source_air": _rec("Listener", "Keyboard", 2),
		"gate": _rec("Gate", "AND", 1), "gate_air": _rec("Gate", "AND", 2),
		"_connections": [_edge("source", "gate"), _edge("source_air", "gate_air")],
	}
	for k in ["source", "source_air"]:
		before[k]["global"] = g.merged({"member": "source"})
	for k in ["gate", "gate_air"]:
		before[k]["global"] = g.merged({"member": "gate"})
	var now := before.duplicate(true)
	now.erase("gate_air")
	now["_connections"] = [_edge("source", "gate")]
	var after := GlobalBricks.follow_edit(before, now, [])
	assert_true(_has_edge(after, "source", "gate"), "the Walk copies stay wired")
	assert_eq(after["_connections"].size(), 1)

## Disconnecting a wire between two copies still unwires the same pair in every other State of the group.
func test_disconnecting_a_copy_wire_still_unwires_the_group():
	var g := {"group": "pair", "all": false}
	var before := {
		"source": _rec("Listener", "Keyboard", 1), "source_air": _rec("Listener", "Keyboard", 2),
		"gate": _rec("Gate", "AND", 1), "gate_air": _rec("Gate", "AND", 2),
		"_connections": [_edge("source", "gate"), _edge("source_air", "gate_air")],
	}
	for k in ["source", "source_air"]:
		before[k]["global"] = g.merged({"member": "source"})
	for k in ["gate", "gate_air"]:
		before[k]["global"] = g.merged({"member": "gate"})
	var now := before.duplicate(true)
	now["_connections"] = [_edge("source", "gate")]
	var after := GlobalBricks.follow_edit(before, now, [])
	assert_eq(after["_connections"].size(), 0, "the Walk wire follows the Air disconnect")

func _pair(category: String, brick_type: String, member: String, props := {}) -> Dictionary:
	var out := {}
	for s in [0, 1]:
		var r := _rec(category, brick_type, 1 << s, props)
		r["global"] = {"group": "p", "member": member, "all": false}
		out[member + ("" if s == 0 else "_air")] = r
	return out

## The runtime ticks every executor of the active State, wired or not (a Sound keeps its bound volume up to date), so
## an executor copy is never dropped (a reported case: the Air Sound copy stopped following its volume).
func test_prune_keeps_executor_copies_with_no_input():
	var snap := _pair("Executor", "Sound", "sound")
	snap["play"] = _rec("Gate", "AND", 1)
	snap["_connections"] = [_edge("play", "sound")]
	var pruned: Dictionary = GlobalBricks.prune_dead_copies(snap)
	assert_true(pruned.has("sound_air"), "the Air Sound copy keeps its per-frame upkeep")

## A gate copy with an input but no output still runs when a GDScript gate does work of its own (or something
## watches it). Those copies stay; a gate copy with no input never runs and goes.
func test_prune_keeps_gate_copies_that_still_do_something():
	var gate_types := ["GDScript"]
	for t in gate_types:
		var g := _pair("Gate", t, "gate")
		g["key"] = _rec("Listener", "Keyboard", 3)
		g["_connections"] = [_edge("key", "gate"), _edge("key", "gate_air")]
		assert_true(GlobalBricks.prune_dead_copies(g).has("gate_air"), "%s gate runs its own work" % t)
	var plain := _pair("Gate", "AND", "gate")
	plain["key"] = _rec("Listener", "Keyboard", 3)
	plain["_connections"] = [_edge("key", "gate"), _edge("key", "gate_air")]
	assert_false(GlobalBricks.prune_dead_copies(plain).has("gate_air"), "an unwatched AND with no output goes")
	var no_input := _pair("Gate", "GDScript", "gate")
	no_input["walk"] = _rec("Executor", "Print", 3)
	no_input["_connections"] = [_edge("gate", "walk"), _edge("gate_air", "walk")]
	assert_false(GlobalBricks.prune_dead_copies(no_input).has("gate_air"), "a gate with no input never runs")
