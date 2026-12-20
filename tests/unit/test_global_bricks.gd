extends GutTest

## Global bricks: a chain shared by several States as linked copies, one copy per State, every wire inside one State.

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

func _edges_cross_states(snap: Dictionary) -> Array:
	var out := []
	for e in snap["_connections"]:
		if GlobalBricks.mask_of(snap[e.from]) & GlobalBricks.mask_of(snap[e.to]) == 0:
			out.append(e)
	return out

## A jump example: Keyboard -> AND -> Motion in Walk, made Global for four States.
func _jump_graph() -> Dictionary:
	return {
		"key": _rec("Listener", "Keyboard", 1, {"key": "Space"}),
		"and": _rec("Gate", "AND", 1),
		"jump": _rec("Executor", "Motion2D", 1, {"vector": Vector2(0, -300)}),
		"esc": _rec("Listener", "Keyboard", 1, {"key": "Escape"}),
		"_connections": [_edge("key", "and"), _edge("and", "jump"), _edge("esc", "and", 1)],
	}

func test_chain_is_the_connected_bricks_of_the_same_states():
	var snap := _jump_graph()
	snap["other"] = _rec("Executor", "Print", 2)
	snap["_connections"].append(_edge("and", "other"))
	var c: Array = GlobalBricks.chain(snap, "jump")
	c.sort()
	assert_eq(c, ["and", "esc", "jump", "key"], "the brick in another State is not part of the chain")

func test_global_copies_the_chain_into_each_chosen_state():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "jump", [0, 1, 2, 3], false, _new_name)
	assert_eq(_bricks(out).size(), 16, "4 bricks in each of 4 States")
	for s in 4:
		var here := _in_state(out, s)
		assert_eq(here.size(), 4, "State %d holds one copy of each brick" % s)
		var keys := here.map(func(k): return out[k].properties.get("key", ""))
		assert_true("Space" in keys and "Escape" in keys)
	assert_eq(out["_connections"].size(), 12, "3 wires in each State")
	assert_eq(_edges_cross_states(out), [], "no wire crosses a State")
	assert_eq(out["jump"].global.group, out[_in_state(out, 2).filter(func(k): return out[k].brick_type == "Motion2D")[0]].global.group)

func test_copies_share_settings_but_not_the_same_dictionary():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "key", [0, 1], false, _new_name)
	var copy: String = _in_state(out, 1).filter(func(k): return out[k].properties.get("key", "") == "Space")[0]
	assert_eq(out[copy].properties.key, "Space")
	assert_eq(out[copy].global.member, out["key"].global.member, "the copy is the same member of the group")
	out[copy].properties["key"] = "W"
	assert_eq(out["key"].properties.key, "Space", "copies are separate records")

func test_wire_ports_are_kept_on_every_copy():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "and", [0, 1], false, _new_name)
	var port1 := (out["_connections"] as Array).filter(func(e): return e.to_port == 1)
	assert_eq(port1.size(), 2, "the port-1 wire exists in both States")

## MagCannon2D Muzzle: the fire executor runs in Armed (0) and Firing (2). Armed's OR and Firing's auto-fire gate both
## drive it, so Side-by-Side drew a wire from the Firing lane back across Empty (1) into Armed.
func _muzzle_graph() -> Dictionary:
	return {
		"or_fire": _rec("Gate", "OR", 1),
		"auto": _rec("Gate", "AND", 4),
		"bolt": _rec("Executor", "Edit Object", 5, {"lifetime": 1.2}),
		"ammo": _rec("Executor", "Variable", 5),
		"_connections": [_edge("or_fire", "bolt"), _edge("or_fire", "ammo"), _edge("auto", "bolt"), _edge("auto", "ammo")],
	}

func test_shared_bricks_become_one_copy_per_state_wired_inside_each_state():
	var before := _muzzle_graph()
	assert_eq(_edges_cross_states(before).size(), 0, "before: masks overlap, so the old check misses it")
	var out: Dictionary = GlobalBricks.set_states(before, "bolt", [0, 2], false, _new_name)
	assert_eq(GlobalBricks.mask_of(out["bolt"]), 1, "the original stays in Armed")
	var firing := _in_state(out, 2)
	firing.sort()
	assert_eq(firing.size(), 3, "Firing: the auto-fire gate and copies of both executors")
	for e in out["_connections"]:
		assert_eq(GlobalBricks.mask_of(out[e.from]), GlobalBricks.mask_of(out[e.to]), "wire %s -> %s stays in one State" % [e.from, e.to])
	assert_eq(out["_connections"].size(), 4, "each gate drives its own State's two executors")
	assert_eq(_in_state(out, 1), [], "nothing is put in Empty")

func test_every_brick_holds_one_state_after_global():
	var out: Dictionary = GlobalBricks.set_states(_muzzle_graph(), "ammo", [0, 2], false, _new_name)
	for k in _bricks(out):
		assert_eq(GlobalBricks.states_of(GlobalBricks.mask_of(out[k])).size(), 1, "%s has one State" % k)
		assert_eq(out[k].state_mask, GlobalBricks.mask_of(out[k]), "%s: both mask fields agree" % k)

func test_unticking_a_state_removes_its_copies_and_their_wires():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "jump", [0, 1, 2], false, _new_name)
	out = GlobalBricks.set_states(out, "jump", [0, 2], false, _new_name)
	assert_eq(_in_state(out, 1), [], "State 1 copies are gone")
	assert_eq(out["_connections"].size(), 6)
	for e in out["_connections"]:
		assert_true(out.has(e.from) and out.has(e.to), "no wire to a removed copy")

func test_unticking_the_original_state_keeps_the_group():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "jump", [0, 1], false, _new_name)
	out = GlobalBricks.set_states(out, "jump", [1], false, _new_name)
	assert_false(out.has("jump"), "the State 0 copy is removed")
	assert_eq(_in_state(out, 1).size(), 4, "the chain lives on in State 1")

func test_all_states_is_recorded_on_the_group():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "key", [0, 1], true, _new_name)
	for k in _bricks(out):
		assert_true(out[k].global.all, k)

func test_all_states_adds_copies_to_states_in_use():
	var snap := _jump_graph()
	snap["menu"] = _rec("Listener", "Keyboard", 1 << 3)
	var out: Dictionary = GlobalBricks.set_states(snap, "key", [0], true, _new_name)
	out = GlobalBricks.sync_all_groups(out, [])
	assert_eq(_in_state(out, 3).size(), 5, "State 3 is in use, so All puts the chain there")

func test_make_local_keeps_or_removes_the_other_copies():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "jump", [0, 1], false, _new_name)
	var keep: Dictionary = GlobalBricks.make_local(out, "jump", true)
	assert_eq(_bricks(keep).size(), 8)
	for k in _bricks(keep):
		assert_false(keep[k].has("global") and not keep[k].global.is_empty(), "%s is independent" % k)
	var only: Dictionary = GlobalBricks.make_local(out, "jump", false)
	assert_eq(_bricks(only).size(), 4, "only this State's copies are left")
	assert_eq(_in_state(only, 1), [])
	assert_eq(only["_connections"].size(), 3)

func test_siblings_are_the_same_member_in_other_states():
	var out: Dictionary = GlobalBricks.set_states(_jump_graph(), "jump", [0, 1, 2], false, _new_name)
	var sib: Array = GlobalBricks.siblings(out, "key")
	assert_eq(sib.size(), 2)
	for k in sib:
		assert_eq(out[k].properties.key, "Space")

func test_save_and_load_keep_the_global_record():
	var src := {"format": "gdlink.graph", "version": 2, "bricks": [
		{"id": "a", "type": "always", "enabled": true, "state_mask": 1, "props": {},
			"editor": {"global": {"group": "g1", "member": "a", "all": false}}},
	], "connections": [], "states": {"names": {}}}
	var loaded: Dictionary = GDLinkGraph.load(src, {"host": "Node2D"})
	assert_eq(loaded.status, "valid", str(loaded.diagnostics))
	var records: Dictionary = GDLinkGraph.to_records(loaded.graph)
	assert_eq(records.bricks[0].get("global", {}), {"group": "g1", "member": "a", "all": false}, "load hands it to the editor")
	var back: Dictionary = GDLinkGraph.from_records(records.bricks, records.connections, records.states)
	assert_eq(back.graph.bricks[0].editor.get("global", {}), {"group": "g1", "member": "a", "all": false}, "save writes it")
	var plain := {"format": "gdlink.graph", "version": 2, "bricks": [
		{"id": "a", "type": "always", "enabled": true, "state_mask": 1, "props": {}}], "connections": [], "states": {"names": {}}}
	var plain_back: Dictionary = GDLinkGraph.from_records(GDLinkGraph.to_records(GDLinkGraph.load(plain, {}).graph).bricks, [], {"names": {}})
	assert_false(plain_back.graph.bricks[0].has("editor"), "a brick that is not Global stores nothing new")

func test_undo_snapshot_keeps_the_global_record():
	var snap: Dictionary = GDLinkEditorGraph.snapshot_brick(Vector2.ZERO, {"category": "Listener", "brick_type": "Always",
		"properties": {"state_mask": 1}, "global": {"group": "g1", "member": "a", "all": true}})
	assert_eq(snap.get("global", {}), {"group": "g1", "member": "a", "all": true})
