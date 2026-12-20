@tool
extends RefCounted

## Global bricks: one chain of bricks shared by several States as linked copies, one copy per State.
## Spec: _agent_sync/designs/STATE_GLOBAL_DESIGN_2026-12-11.md.
##
## A Global copy is an ordinary brick holding exactly one State. Its "global" record ({"group", "member", "all"}) names
## its group, which brick of the chain it is (member), and whether the group follows every State in use (all). Copies
## of one member share every setting but their State. Every wire stays inside one State: a wire between two members is
## repeated in each State, a wire to a brick outside the group goes to the copy in that brick's State.
##
## The functions work on editor graph snapshots (GraphHistory._serialize_graph_state: brick name -> record, plus
## "_connections") and return a new snapshot; the editor applies it as one undo step. The runtime never reads "global":
## it runs the copies as the ordinary bricks they are.

const STATE_COUNT := 30

static func mask_of(rec: Dictionary) -> int:
	return int(rec.get("properties", {}).get("state_mask", rec.get("state_mask", 1)))

static func states_of(mask: int) -> Array:
	var out := []
	for i in STATE_COUNT:
		if mask & (1 << i):
			out.append(i)
	return out

static func global_of(rec: Dictionary) -> Dictionary:
	var g = rec.get("global", {})
	return g if g is Dictionary else {}

static func is_global(rec: Dictionary) -> bool:
	return not global_of(rec).is_empty()

static func brick_names(snap: Dictionary) -> Array:
	return snap.keys().filter(func(k): return not String(k).begins_with("_"))

static func _set_mask(rec: Dictionary, mask: int) -> void:
	var props: Dictionary = rec.get("properties", {})
	props["state_mask"] = mask
	rec["properties"] = props
	rec["state_mask"] = mask

## The chain a Global switch acts on. For a brick that is not Global: the bricks that hold exactly the same States, are
## not Global themselves, and are wired to it directly, through each other, or through one brick of other States that
## does not run in all of the chain's States (a brick that runs wherever the chain runs, such as an Always listener in
## every State, is a shared input and links nothing). For a Global copy: its group's copies in its State.
static func chain(snap: Dictionary, brick: String) -> Array:
	if not snap.has(brick):
		return []
	var mask := mask_of(snap[brick])
	var g := global_of(snap[brick])
	if not g.is_empty():
		return brick_names(snap).filter(func(k): return global_of(snap[k]).get("group",
				"") == g.group and mask_of(snap[k]) == mask)
	var neighbours := {}
	for e in snap.get("_connections", []):
		var a := String(e.get("from", ""))
		var b := String(e.get("to", ""))
		neighbours[a] = neighbours.get(a, []) + [b]
		neighbours[b] = neighbours.get(b, []) + [a]
	var seen := {brick: true}
	var todo := [brick]
	while not todo.is_empty():
		var cur: String = todo.pop_back()
		# A wired brick of the same States joins; so does one wired to the same brick of other States (the five fire
		# executors one gate drives are one chain even though their gate is not shared).
		var reach: Array = neighbours.get(cur, []).duplicate()
		for nb in neighbours.get(cur, []):
			if snap.has(nb) and mask_of(snap[nb]) != mask and mask_of(snap[nb]) & mask != mask:
				reach.append_array(neighbours.get(nb, []))
		for nb in reach:
			if seen.has(nb) or not snap.has(nb) or is_global(snap[nb]) or mask_of(snap[nb]) != mask:
				continue
			seen[nb] = true
			todo.append(nb)
	var out := seen.keys()
	out.sort()
	return out

## The copies of the same member as brick, in its group's other States.
static func siblings(snap: Dictionary, brick: String) -> Array:
	if not snap.has(brick):
		return []
	var g := global_of(snap[brick])
	if g.is_empty():
		return []
	return brick_names(snap).filter(func(k): return k != brick and global_of(snap[k]).get("group", "") == g.group \
		and global_of(snap[k]).get("member", "") == g.get("member", ""))

## The States a group has copies in.
static func group_states(snap: Dictionary, group: String) -> Array:
	var mask := 0
	for k in brick_names(snap):
		if global_of(snap[k]).get("group", "") == group:
			mask |= mask_of(snap[k])
	return states_of(mask)

## Every State some brick of the graph is in, plus extra_states (named States).
static func states_in_use(snap: Dictionary, extra_states: Array) -> Array:
	var mask := 0
	for k in brick_names(snap):
		mask |= mask_of(snap[k])
	for s in extra_states:
		if int(s) >= 0 and int(s) < STATE_COUNT:
			mask |= 1 << int(s)
	return states_of(mask)

## Make brick's chain Global in exactly the targets States (a list of State indexes), or change the States of the group
## brick belongs to. all_states records "every State in use" on the group (sync_all_groups keeps it true). Copies are
## named by new_name (() -> String). A State dropped from targets loses its copies and their wires; a brick that is not
## Global yet keeps its name, in the first of its States that is a target (or the first target). chosen (bricks of the
## chain, for a chain that is not Global yet) limits the group to those bricks; empty means the whole chain.
static func set_states(snap: Dictionary, brick: String, targets: Array, all_states: bool, new_name: Callable,
		chosen: Array = []) -> Dictionary:
	var out: Dictionary = snap.duplicate(true)
	if not out.has(brick):
		return out
	var wanted := []
	for t in targets:
		var s := int(t)
		if s >= 0 and s < STATE_COUNT and not s in wanted:
			wanted.append(s)
	wanted.sort()
	if wanted.is_empty():
		return out
	var g := global_of(out[brick])
	var group: String = g.get("group", "global_%s" % brick)

	# member_of: every brick of the group (or the chain about to become one) -> its member key.
	var member_of := {}
	if g.is_empty():
		for b in chain(out, brick):
			if chosen.is_empty() or b in chosen or b == brick:
				member_of[b] = b
	else:
		for b in brick_names(out):
			var bg := global_of(out[b])
			if bg.get("group", "") == group:
				member_of[b] = bg.get("member", b)

	# One template record per member: its copy in the lowest State, taken before anything changes.
	var templates := {}
	var template_state := {}
	for b in member_of:
		var m: String = member_of[b]
		var low: int = states_of(mask_of(out[b]))[0] if mask_of(out[b]) != 0 else 0
		if not templates.has(m) or low < template_state[m]:
			templates[m] = out[b].duplicate(true)
			template_state[m] = low

	# Place the existing bricks: each keeps one target State, or is removed.
	var copies := {}  # member -> {State: brick name}
	var removed := {}
	var names := member_of.keys()
	names.sort()
	for b in names:
		var m: String = member_of[b]
		if not copies.has(m):
			copies[m] = {}
		var keep := -1
		for s in wanted:
			if mask_of(out[b]) & (1 << s) and not copies[m].has(s):
				keep = s
				break
		if keep == -1 and g.is_empty():
			for s in wanted:
				if not copies[m].has(s):
					keep = s
					break
		if keep == -1:
			removed[b] = true
			continue
		copies[m][keep] = b
		_set_mask(out[b], 1 << keep)
		out[b]["global"] = {"group": group, "member": m, "all": all_states}

	# Copies for the target States a member has no brick in yet.
	var members := templates.keys()
	members.sort()
	for m in members:
		for s in wanted:
			if copies[m].has(s):
				continue
			var rec: Dictionary = templates[m].duplicate(true)
			_set_mask(rec, 1 << s)
			rec["global"] = {"group": group, "member": m, "all": all_states}
			var n := String(new_name.call())
			out[n] = rec
			copies[m][s] = n

	# Wires: inside the group repeated per State; to an outside brick, to the copy in that brick's State(s).
	var internal := []
	var edges := []
	var seen := {}
	var add_edge := func(e: Dictionary) -> void:
		var key := "%s:%d->%s:%d" % [e.from, int(e.from_port), e.to, int(e.to_port)]
		if not seen.has(key):
			seen[key] = true
			edges.append(e)
	for e in out.get("_connections", []):
		var f := String(e.get("from", ""))
		var t := String(e.get("to", ""))
		var fm = member_of.get(f)
		var tm = member_of.get(t)
		if fm == null and tm == null:
			add_edge.call(e)
		elif fm != null and tm != null:
			internal.append([fm, tm, int(e.get("from_port", 0)), int(e.get("to_port", 0))])
		else:
			var other := t if fm != null else f
			var m: String = fm if fm != null else tm
			if not out.has(other) or removed.has(other):
				continue
			var hit := []
			for s in states_of(mask_of(out[other])):
				if copies[m].has(s):
					hit.append(s)
			if hit.is_empty():
				# No copy shares a State with the other end. A wire that never ran (its ends shared no State before
				# either) stays on its brick, so nothing is lost; a wire to a copy just removed goes with that copy.
				var own := f if fm != null else t
				if out.has(own) and not removed.has(own):
					add_edge.call(e)
				continue
			for s in hit:
				var copy: String = copies[m][s]
				add_edge.call({"from": copy if fm != null else f, "from_port": int(e.get("from_port", 0)),
					"to": t if fm != null else copy, "to_port": int(e.get("to_port", 0))})
	for s in wanted:
		for p in internal:
			add_edge.call({"from": copies[p[0]][s], "from_port": p[2], "to": copies[p[1]][s], "to_port": p[3]})
	out["_connections"] = edges
	for b in removed:
		out.erase(b)
	return out

## Groups set to All States get a copy in every State in use (by any brick, or named in extra_states).
static func sync_all_groups(snap: Dictionary, extra_states: Array) -> Dictionary:
	var out: Dictionary = snap
	var done := {}
	for k in brick_names(snap):
		var g := global_of(snap[k])
		if g.is_empty() or not g.get("all", false) or done.has(g.group):
			continue
		done[g.group] = true
		var targets := states_in_use(out, extra_states)
		var first := ""
		for b in brick_names(out):
			if global_of(out[b]).get("group", "") == g.group:
				first = b
				break
		if first != "" and targets != group_states(out, g.group):
			out = set_states(out, first, targets, true, func(): return _fresh_name(out))
	return out.duplicate(true) if out == snap else out

static func _fresh_name(snap: Dictionary) -> String:
	var n := "brick_%d" % randi()
	while snap.has(n):
		n = "brick_%d" % randi()
	return n

## A name giver for new copies: never a name in snap, never the same name twice.
static func namer(snap: Dictionary) -> Callable:
	var taken := {}
	for k in snap.keys():
		taken[String(k)] = true
	return func() -> String:
		var n := "brick_%d" % randi()
		while taken.has(n):
			n = "brick_%d" % randi()
		taken[n] = true
		return n

# ---- edits on one copy follow through to its group ------------------------------------------------------------------

## The settings every copy of a member shares (everything but its State, place and view state).
static func shared_of(rec: Dictionary) -> Dictionary:
	var props: Dictionary = rec.get("properties", {}).duplicate(true)
	props.erase("state_mask")
	return {"properties": props, "brick_type": rec.get("brick_type", ""), "brick_name": rec.get("brick_name", ""),
		"enabled": rec.get("enabled", true), "debug_verbose": rec.get("debug_verbose", false),
		"brick_color": rec.get("brick_color", null)}

static func _give_shared(from: Dictionary, to: Dictionary) -> void:
	var s := shared_of(from)
	var props: Dictionary = s.properties
	props["state_mask"] = mask_of(to)
	to["properties"] = props
	for f in ["brick_type", "brick_name", "enabled", "debug_verbose", "brick_color"]:
		to[f] = s[f]

static func _any_global(snap: Dictionary) -> bool:
	for k in brick_names(snap):
		if is_global(snap[k]):
			return true
	return false

static func _edge_key(e: Dictionary) -> String:
	return "%s:%d->%s:%d" % [String(e.get("from", "")), int(e.get("from_port", 0)), String(e.get("to", "")),
			int(e.get("to_port", 0))]

## The copy of member in state, or "".
static func _copy_in(snap: Dictionary, group: String, member: String, state: int) -> String:
	for k in brick_names(snap):
		var g := global_of(snap[k])
		if g.get("group", "") == group and g.get("member", "") == member and mask_of(snap[k]) == 1 << state:
			return k
	return ""

## [from group, from member, to group, to member] when e joins two Global copies in one State (of one group, or of two
## groups), else [].
static func _group_edge(snap: Dictionary, e: Dictionary) -> Array:
	var f := String(e.get("from", ""))
	var t := String(e.get("to", ""))
	if not snap.has(f) or not snap.has(t):
		return []
	var gf := global_of(snap[f])
	var gt := global_of(snap[t])
	var mask := mask_of(snap[f])
	if gf.is_empty() or gt.is_empty() or mask != mask_of(snap[t]) or states_of(mask).size() != 1:
		return []
	return [gf.group, gf.get("member", f), gt.group, gt.get("member", t)]

## The States both groups have copies in.
static func _shared_states(snap: Dictionary, group_a: String, group_b: String) -> Array:
	var b := group_states(snap, group_b)
	return group_states(snap, group_a).filter(func(s): return s in b)

## An ordinary editor edit turned before into now; return now with the edit carried to the Global groups it touched:
## - settings (properties, type, name, on/off, debug, colour) changed on one copy reach every copy of that member;
## - a wire added or removed between two Global copies in one State (of one group or of two) is added or removed in
##   every State both have copies in;
## - a copy's States changed: Add puts the whole group in the added States, Assign moves the group out of the copy's
##   State into the new one, Remove (mask 0) takes the group out of that State; a group left in no State becomes local
##   bricks (a brick in no State goes to State 0, as for any brick);
## - groups set to All States follow when the States in use change.
## A wire between a copy and a local brick is the local brick's own and is not repeated.
static func follow_edit(before: Dictionary, now: Dictionary, extra_states: Array) -> Dictionary:
	if not _any_global(before) and not _any_global(now):
		return now
	var out: Dictionary = now.duplicate(true)

	# Settings.
	for k in brick_names(out):
		if not is_global(out[k]) or not before.has(k) or shared_of(out[k]) == shared_of(before[k]):
			continue
		for sib in siblings(out, k):
			_give_shared(out[k], out[sib])

	# Wires between copies.
	var before_keys := {}
	for e in before.get("_connections", []):
		before_keys[_edge_key(e)] = true
	var now_keys := {}
	for e in out.get("_connections", []):
		now_keys[_edge_key(e)] = true
	var to_add := []
	var to_remove := {}
	for e in out.get("_connections", []):
		if not before_keys.has(_edge_key(e)):
			var ge := _group_edge(out, e)
			if not ge.is_empty():
				to_add.append([ge, int(e.get("from_port", 0)), int(e.get("to_port", 0))])
	for e in before.get("_connections", []):
		# A wire lost with a deleted brick (or a brick no longer Global) is not a disconnect: only the group's
		# other copies' wires are left as they are.
		if not now_keys.has(_edge_key(e)) and out.has(String(e.from)) and out.has(String(e.to)) \
				and not _group_edge(out, e).is_empty():
			var ge := _group_edge(before, e)
			if not ge.is_empty():
				to_remove[_edge_key(e)] = [ge, int(e.get("from_port", 0)), int(e.get("to_port", 0))]
	var edges: Array = out.get("_connections", [])
	for item in to_add:
		var ge: Array = item[0]
		for s in _shared_states(out, ge[0], ge[2]):
			var a := _copy_in(out, ge[0], ge[1], s)
			var b := _copy_in(out, ge[2], ge[3], s)
			var e := {"from": a, "from_port": item[1], "to": b, "to_port": item[2]}
			if a != "" and b != "" and not now_keys.has(_edge_key(e)):
				now_keys[_edge_key(e)] = true
				edges.append(e)
	for key in to_remove:
		var item: Array = to_remove[key]
		var ge: Array = item[0]
		var drop := {}
		for s in _shared_states(out, ge[0], ge[2]):
			drop[_edge_key({"from": _copy_in(out, ge[0], ge[1], s), "from_port": item[1],
				"to": _copy_in(out, ge[2], ge[3], s), "to_port": item[2]})] = true
		edges = edges.filter(func(e): return not drop.has(_edge_key(e)))
	out["_connections"] = edges

	# States.
	var targets_by_group := {}
	var all_by_group := {}
	for k in brick_names(out):
		var g := global_of(out[k])
		if g.is_empty() or not before.has(k) or global_of(before[k]).get("group", "") != g.group:
			continue
		var o := mask_of(before[k])
		var n := mask_of(out[k])
		if o == n:
			continue
		var gs: Array = targets_by_group.get(g.group, group_states(before, g.group))
		for s in states_of(o):
			if not n & (1 << s):
				gs.erase(s)
		for s in states_of(n):
			if not s in gs:
				gs.append(s)
		targets_by_group[g.group] = gs
		all_by_group[g.group] = bool(g.get("all", false))
	for group in targets_by_group:
		var gs: Array = targets_by_group[group]
		var members := brick_names(out).filter(func(k): return global_of(out[k]).get("group", "") == group)
		if gs.is_empty():
			for k in members:
				out[k].erase("global")
				if mask_of(out[k]) == 0:
					_set_mask(out[k], 1)
			continue
		var anchor: String = members[0]
		for k in members:
			if mask_of(out[k]) != 0:
				anchor = k
				break
		out = set_states(out, anchor, gs, all_by_group[group], namer(out))

	# All States.
	if states_in_use(out, extra_states) != states_in_use(before, extra_states):
		out = sync_all_groups(out, extra_states)
	return out

## Gates that do work of their own when they run, so they matter with no output: GDScript runs its script.
static func gate_works_unwired(brick_type: String) -> bool:
	var kinds := ["GDScript", "gdscript"]
	return brick_type in kinds

## Remove the Global gate copies that do nothing in their State (wires never cross a State, so a copy's wires are its
## State's): one with no input never runs; one with no output drives nothing, unless an Executor listener watches the
## brick or the gate does work of its own (gate_works_unwired). Repeated until none is left, with their wires.
## Executor copies stay: the runtime ticks every executor of the active State, wired or not (a Sound refreshes its bound
## volume). Listener copies stay (a listener may only expose values); local bricks are never touched.
static func prune_dead_copies(snap: Dictionary) -> Dictionary:
	var out: Dictionary = snap.duplicate(true)
	while true:
		var ins := {}
		var outs := {}
		for e in out.get("_connections", []):
			outs[String(e.from)] = true
			ins[String(e.to)] = true
		var watched := {}
		for k in brick_names(out):
			var id := String(out[k].get("properties", {}).get("executor_id", ""))
			if id != "":
				watched[id] = true
		var dead := []
		for k in brick_names(out):
			if not is_global(out[k]) or String(out[k].get("brick_category", out[k].get("category", ""))) != "Gate":
				continue
			if not ins.has(k):
				dead.append(k)
			elif not outs.has(k) and not gate_works_unwired(String(out[k].get("brick_type", ""))) \
					and not watched.has(k) and siblings(out, k).all(func(sib): return not watched.has(sib)):
				dead.append(k)
		if dead.is_empty():
			return out
		for k in dead:
			out.erase(k)
		out["_connections"] = (out.get("_connections",
				[]) as Array).filter(func(e): return out.has(String(e.from)) and out.has(String(e.to)))
	return out

## What is wrong with the Global groups of snap (empty when every group is consistent): a copy in more than one State,
## two copies of a member in one State, copies of a member whose settings differ.
static func problems(snap: Dictionary) -> Array:
	var out := []
	var seen := {}   # group|member|State -> brick
	var first := {}  # group|member -> brick
	var names := brick_names(snap)
	names.sort()
	for k in names:
		var g := global_of(snap[k])
		if g.is_empty():
			continue
		var label := _label(snap[k], k)
		var states := states_of(mask_of(snap[k]))
		if states.size() != 1:
			out.append("Global %s is in more than one State (%s); a copy holds one State." % [label,
					", ".join(states.map(func(s): return str(s)))])
		var member := "%s|%s" % [g.get("group", ""), g.get("member", "")]
		for s in states:
			var key := "%s|%d" % [member, s]
			if seen.has(key):
				out.append("Global %s has two copies in State %d." % [label, s])
			seen[key] = k
		if not first.has(member):
			first[member] = k
		elif shared_of(snap[first[member]]) != shared_of(snap[k]):
			out.append("Global %s: settings differ between copies." % label)
	return out

static func _label(rec: Dictionary, key: String) -> String:
	var n := str(rec.get("brick_name", "")).strip_edges()
	return "%s '%s'" % [rec.get("brick_type", "brick"), n if not n.is_empty() else key]

## Leave the group. keep_others: every copy stays, all independent. Otherwise only the copies in brick's State stay
## (independent) and the group's other copies are removed with their wires.
static func make_local(snap: Dictionary, brick: String, keep_others: bool) -> Dictionary:
	var out: Dictionary = snap.duplicate(true)
	if not out.has(brick):
		return out
	var g := global_of(out[brick])
	if g.is_empty():
		return out
	var mask := mask_of(out[brick])
	for k in brick_names(out):
		if global_of(out[k]).get("group", "") != g.group:
			continue
		if keep_others or mask_of(out[k]) == mask:
			out[k].erase("global")
		else:
			out.erase(k)
	out["_connections"] = (out.get("_connections", []) as Array).filter(func(e): return out.has(String(e.get("from",
			""))) and out.has(String(e.get("to", ""))))
	return out
