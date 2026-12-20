extends GutTest
const PerfBudget = preload("res://tests/perf/perf_budget.gd")

## What one broadcast Message (Target empty: every object) costs in a scene the size of a real level.
##
## A broadcast reaches every runtime and every on_message hook in the scene tree. A busy 2D wave level (about
## 1,300 nodes, 53-94 runtimes) sends one nearly every tick; on 2026-12-12 that send alone took about 0.74 ms (release
## build), most of a tick's brick time. The budget keeps a broadcast cheap. Delivery itself is covered by the message
## tests; this one checks every runtime still gets the message.

const PLAIN_NODES := 1200
const RUNTIMES := 60
const TICKS := 60
const RUNS := 5
## Per broadcast, debug build, scene of PLAIN_NODES + RUNTIMES hosts: about 1,800 us before the 2026-12-12 change
## (method names, node path and node-name strings built at every node), about 850 us after. The walk itself (several
## engine calls per node) is what is left; a recipient list kept until the tree changes would remove it (open design
## question: a script attached at runtime would need to invalidate it).
const BROADCAST_BUDGET_USEC := 1200.0

var _root: Node

func after_each() -> void:
	if is_instance_valid(_root):
		_root.free()

func _graph(bricks: Array, edges: Array) -> Dictionary:
	return {"format": "gdlink.graph", "version": 2, "bricks": bricks,
		"connections": edges.map(func(e): return {"from": e[0], "to": e[1], "to_port": 0}), "states": {"names": {}}}

func _brick(id: String, type: String, props := {}) -> Dictionary:
	return {"id": id, "type": type, "enabled": true, "state_mask": 1, "props": props}

func _host(parent: Node, name: String, graph: Dictionary) -> Node:
	var host := Node2D.new()
	host.name = name
	host.set_meta("logic_bricks_data", graph)
	host.set_meta("local_variables", {})
	parent.add_child(host)
	var rt: Node = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"  # as in saved scenes
	host.add_child(rt)
	return host

## Plain nodes in a tree of depth ~3 (like a level: groups of props), RUNTIMES idle hosts, one sender.
func _build_scene() -> void:
	_root = Node.new()
	_root.name = "Level"
	add_child(_root)
	var group: Node = null
	for i in PLAIN_NODES:
		if i % 20 == 0:
			group = Node2D.new()
			group.name = "Group%d" % i
			_root.add_child(group)
		var n := Node2D.new()
		n.name = "Prop%d" % i
		group.add_child(n)
	var idle := _graph([_brick("on", "always"), _brick("g", "and"),
		_brick("keep", "state_executor", {"mode": "Set State", "state_index": 0})], [["on", "g"], ["g", "keep"]])
	for i in RUNTIMES - 1:
		_host(_root, "Idle%d" % i, idle)
	_host(_root, "Sender", _graph([_brick("on", "always"), _brick("g", "and"),
		_brick("send", "message_executor", {"subject": "ping", "target": "", "body": "x"})], [["on", "g"], ["g", "send"]]))

func _tick_usec(scheduler) -> float:
	var samples: Array[float] = []
	for r in RUNS:
		var t0 := Time.get_ticks_usec()
		for t in TICKS:
			scheduler.tick_now(1.0 / 60.0)
		samples.append(float(Time.get_ticks_usec() - t0) / TICKS)
	samples.sort()
	return samples[RUNS / 2]

func test_broadcast_reaches_every_runtime_within_budget() -> void:
	_build_scene()
	var scheduler = GDLinkScheduler.get_instance()
	assert_not_null(scheduler)
	if scheduler == null:
		return
	assert_eq(int(scheduler.get_stats().runtimes), RUNTIMES, "only this test's runtimes are registered")
	var before := int(scheduler.get_stats().delivered)
	scheduler.tick_now(1.0 / 60.0)
	scheduler.tick_now(1.0 / 60.0)
	assert_eq(int(scheduler.get_stats().delivered) - before, RUNTIMES, "one broadcast reaches every runtime once")
	var with_send := _tick_usec(scheduler)
	# The same scene with the sender's Message switched off: the difference is the broadcast.
	var sender_rt: Node = _root.get_node("Sender").get_child(0)
	sender_rt.stop_runtime()
	var without_send := _tick_usec(scheduler) * RUNTIMES / (RUNTIMES - 1)
	var cost := with_send - without_send
	gut.p("[BROADCAST COST] %.1f us per broadcast (tick %.1f with, %.1f without; budget %.0f)" % [cost, with_send, without_send, BROADCAST_BUDGET_USEC])
	PerfBudget.within(self, cost, BROADCAST_BUDGET_USEC, "one broadcast in a %d-node scene (us)" % (PLAIN_NODES + RUNTIMES * 2))
