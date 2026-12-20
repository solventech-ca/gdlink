extends "res://addons/gut/test.gd"
## GDLinkScheduler (cases from tests/fixtures/scheduler4): one shared tick, snapshot message delivery, registration order, lifecycle,
## once-per-tick global timers, limits, the physics accumulator and re-entry. Ticks are driven by hand (tick_now, or
## advance_clock for the real accumulator) with Engine.time_scale = 0 so no engine-driven tick interferes.
## Counters are compared as deltas: the scheduler lives for the whole run.
const _GraphStore = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")  # writes graphs in the 2.0 format

var _old_scale := 1.0
var trace: Array = []  # [event, label, ...] appended by trace runtimes and hooks

## A factory-only stand-in for a runtime: records when it runs and what it receives, and can act during its tick.
## It does no dispatch of its own: delivery and ordering come from the real native scheduler/dispatcher.
const TRACE_SRC := """extends Node
var test
var label := ""
var inbox: Array = []
var on_tick: Callable
func _scheduled_tick(delta: float) -> void:
	test.trace.append(["tick", label])
	if on_tick.is_valid():
		on_tick.call(self)
func _store_received_message(subject: String, body: String, sender: Node) -> void:
	inbox.append(body)
	test.trace.append(["inbox", label, body])
"""
const HOOK_SRC := """extends Node
var test
func on_message(subject: String, body: String, sender) -> void:
	test.trace.append(["hook", String(name), body])
"""
var _trace_script: GDScript
var _hook_script: GDScript

func before_all():
	_trace_script = GDScript.new()
	_trace_script.source_code = TRACE_SRC
	_trace_script.reload()
	_hook_script = GDScript.new()
	_hook_script.source_code = HOOK_SRC
	_hook_script.reload()

func before_each():
	_old_scale = Engine.time_scale
	Engine.time_scale = 0.0
	trace.clear()

func after_each():
	get_tree().paused = false
	Engine.time_scale = _old_scale
	# Later scripts read the last physics delta without waiting a frame: let one run at normal speed.
	await get_tree().physics_frame
	await get_tree().physics_frame

# ── helpers ──────────────────────────────────────────────────────────────────────────────────────────────────────

func _b(name: String, cat: String, type: String, props := {}) -> Dictionary:
	return {"name": name, "category": cat, "brick_type": type, "enabled": true, "properties": props}

func _host(host_name: String, bricks: Array, conns: Array, locals := {}) -> Node:
	var host := Node2D.new()
	host.name = host_name
	host.set_meta("logic_bricks_data", _GraphStore.stored_from_records({"bricks": bricks, "connections": conns}))
	host.set_meta("local_variables", locals)
	var rt = ClassDB.instantiate("GDLinkRuntime")
	rt.name = "GDLinkRuntime"
	host.add_child(rt)
	return host

## A real runtime that sends `ping` with `body` every tick (Always, non-pulse), broadcast or to `target`.
func _sender(host_name := "Sender", body := "", target := "") -> Node:
	return _host(host_name, [
		_b("always", "Listener", "Always", {"use_pulse_mode": false}), _b("g", "Gate", "AND"),
		_b("send", "Executor", "Message", {"subject": "ping", "body": body, "target": target})],
		[{"from_brick": "always", "to_brick": "g"}, {"from_brick": "g", "to_brick": "send"}])

func _receiver(host_name := "Receiver") -> Node:
	return _host(host_name, [
		_b("hear", "Listener", "Message", {"subject": "ping"}), _b("g", "Gate", "AND"),
		_b("count", "Executor", "Variable", {"operation": "Add", "property_name": "heard", "value": 1.0, "scope": "Local"})],
		[{"from_brick": "hear", "to_brick": "g"}, {"from_brick": "g", "to_brick": "count"}], {"heard": 0.0})

## A host with a trace runtime child named GDLinkRuntime (so a broadcast reaches it); not registered yet.
func _trace_host(label: String) -> Node:
	var host := Node2D.new()
	host.name = "Host_" + label
	var rt := Node.new()
	rt.set_script(_trace_script)
	rt.name = "GDLinkRuntime"
	rt.test = self
	rt.label = label
	host.add_child(rt)
	return host

func _rt(host: Node) -> Node:
	return host.get_node("GDLinkRuntime")

func _scheduler():
	if not GDLinkScheduler.is_active():
		await get_tree().process_frame  # the scheduler is added to the root deferred
	var s = GDLinkScheduler.get_instance()
	assert_not_null(s, "a scheduler exists once a runtime has started")
	return s

## The scheduler, with nothing queued from earlier tests.
func _fresh_scheduler():
	var starter := _receiver("Starter")
	add_child(starter)
	var s = await _scheduler()
	starter.free()
	s.tick_now()
	s.tick_now()
	trace.clear()
	return s

func _heard(host: Node) -> float:
	return float(host.get_meta("local_variables").get("heard", 0.0))

func _labels(kind: String) -> Array:
	var out := []
	for e in trace:
		if e[0] == kind:
			out.append(e[1])
	return out

func _delta(s, before: Dictionary, key: String) -> int:
	return int(s.get_stats()[key]) - int(before[key])

## Send one message through the real native Message executor on behalf of `runtime_node`.
func _send_raw(runtime_node: Node, target: String, body: String) -> void:
	var ex = ClassDB.instantiate("MessageExecutor")
	ex.set_property("subject", "ping")
	ex.set_property("target", target)
	ex.set_property("body", body)
	ex.execute(runtime_node)
	ex.free()

# ── snapshot delivery ────────────────────────────────────────────────────────────────────────────────────────────

func _first_heard_tick(sender_first: bool) -> int:
	await _fresh_scheduler()
	var sender := _sender()
	var receiver := _receiver()
	if sender_first:
		add_child(sender)
		add_child(receiver)
	else:
		add_child(receiver)
		add_child(sender)
	var s = await _scheduler()
	var seen := -1
	for i in range(1, 6):
		s.tick_now()
		if _heard(receiver) > 0.0:
			seen = i
			break
	sender.free()
	receiver.free()
	return seen

func test_message_sent_in_tick_1_is_seen_in_tick_2_in_both_node_orders():
	var a := await _first_heard_tick(true)
	var b := await _first_heard_tick(false)
	assert_eq(a, 2, "sender before the receiver: sent in tick 1, seen in tick 2")
	assert_eq(b, 2, "sender after the receiver: sent in tick 1, seen in tick 2")

func test_broadcast_reaches_runtimes_in_registration_order_not_tree_order():
	var s = await _fresh_scheduler()
	var hosts := {}
	for label in ["A", "B", "C"]:  # tree order A, B, C
		hosts[label] = _trace_host(label)
		add_child_autofree(hosts[label])
	for label in ["C", "A", "B"]:  # registration order C, A, B
		GDLinkScheduler.register_runtime(_rt(hosts[label]))
	var sender := _sender("OrderSender", "m1")
	add_child_autofree(sender)  # registers last
	s.tick_now()  # the sender broadcasts
	_rt(sender).stop_runtime()
	trace.clear()
	s.tick_now()  # delivered
	assert_eq(_labels("inbox"), ["C", "A", "B"], "runtime inboxes are filled in registration order")
	assert_eq(_labels("tick"), ["C", "A", "B"], "runtimes run in registration order")
	for label in hosts:
		GDLinkScheduler.unregister_runtime(_rt(hosts[label]))

func test_reply_sent_during_a_tick_waits_for_the_next_snapshot():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child_autofree(b)
	GDLinkScheduler.register_runtime(_rt(a))
	GDLinkScheduler.register_runtime(_rt(b))
	_rt(a).on_tick = func(n):  # A forwards once it has something
		if not n.inbox.is_empty() and not n.has_meta("sent"):
			n.set_meta("sent", true)
			_send_raw(n, "Host_B", "second")
	_send_raw(_rt(b), "Host_A", "first")  # queued before tick 1
	s.tick_now()  # tick 1: A receives "first" and sends "second"
	assert_eq(_rt(a).inbox, ["first"])
	assert_eq(_rt(b).inbox, [], "a message sent during tick 1 is not delivered in tick 1")
	s.tick_now()  # tick 2
	assert_eq(_rt(b).inbox, ["second"], "it arrives with the next snapshot")
	for h in [a, b]:
		GDLinkScheduler.unregister_runtime(_rt(h))

# ── lifecycle ────────────────────────────────────────────────────────────────────────────────────────────────────

func test_unregister_mid_tick_takes_effect_next_tick():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child_autofree(b)
	GDLinkScheduler.register_runtime(_rt(a))
	GDLinkScheduler.register_runtime(_rt(b))
	_rt(a).on_tick = func(_n): GDLinkScheduler.unregister_runtime(_rt(b))
	s.tick_now()
	assert_eq(_labels("tick"), ["A", "B"], "B, still live and in the tree, still runs in the tick it was unregistered")
	trace.clear()
	_rt(a).on_tick = Callable()
	s.tick_now()
	assert_eq(_labels("tick"), ["A"], "from the next tick B is no longer run")
	GDLinkScheduler.unregister_runtime(_rt(a))

func test_register_mid_tick_first_runs_next_tick():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child_autofree(b)
	GDLinkScheduler.register_runtime(_rt(a))
	_rt(a).on_tick = func(_n): GDLinkScheduler.register_runtime(_rt(b))
	s.tick_now()
	assert_eq(_labels("tick"), ["A"], "a runtime registered during a tick does not run in it")
	trace.clear()
	_rt(a).on_tick = Callable()
	s.tick_now()
	assert_eq(_labels("tick"), ["A", "B"], "it first runs in the next tick")
	GDLinkScheduler.register_runtime(_rt(b))  # duplicate registration is ignored
	trace.clear()
	s.tick_now()
	assert_eq(_labels("tick"), ["A", "B"], "registering twice does not run it twice")
	for h in [a, b]:
		GDLinkScheduler.unregister_runtime(_rt(h))

func test_runtime_freed_mid_tick_is_skipped_at_once():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child(b)
	GDLinkScheduler.register_runtime(_rt(a))
	GDLinkScheduler.register_runtime(_rt(b))
	_rt(a).on_tick = func(_n): b.free()
	s.tick_now()
	assert_eq(_labels("tick"), ["A"], "a runtime freed earlier in the same tick is not called")
	_rt(a).on_tick = Callable()
	s.tick_now()
	assert_eq(s.get_registered_runtimes().size(), 1, "and it is removed from the scheduler")
	GDLinkScheduler.unregister_runtime(_rt(a))

func test_runtime_that_left_the_tree_mid_tick_is_skipped():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child(b)
	GDLinkScheduler.register_runtime(_rt(a))
	GDLinkScheduler.register_runtime(_rt(b))
	_rt(a).on_tick = func(_n): remove_child(b)
	s.tick_now()
	assert_eq(_labels("tick"), ["A"], "a runtime detached earlier in the same tick is not called")
	GDLinkScheduler.unregister_runtime(_rt(a))
	GDLinkScheduler.unregister_runtime(_rt(b))
	b.free()

func test_stopped_recipient_drops_queued_message_and_counts_it():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child_autofree(b)
	GDLinkScheduler.register_runtime(_rt(b))
	_send_raw(_rt(a), "Host_B", "x")             # queued for B
	GDLinkScheduler.unregister_runtime(_rt(b))   # B stops before delivery
	var before: Dictionary = s.get_stats()
	s.tick_now()
	assert_eq(_rt(b).inbox, [], "a stopped (unregistered) runtime is not given queued messages")
	assert_eq(_delta(s, before, "dropped_inactive"), 1, "and the drop is counted")

func test_freed_recipient_is_counted_not_crashed():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child(b)
	GDLinkScheduler.register_runtime(_rt(b))
	_send_raw(_rt(a), "Host_B", "x")
	var before: Dictionary = s.get_stats()
	b.free()
	s.tick_now()
	assert_eq(_delta(s, before, "dropped_freed"), 1, "a message to a freed runtime is dropped and counted")

func test_hook_is_called_in_tree_and_skipped_when_detached():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	add_child_autofree(a)
	var hook := Node.new()
	hook.name = "HookNode"
	hook.set_script(_hook_script)
	hook.test = self
	add_child(hook)
	_send_raw(_rt(a), "HookNode", "h1")
	assert_eq(_labels("hook"), [], "a hook is not called at send time")
	s.tick_now()
	assert_eq(_labels("hook"), ["HookNode"], "an in-tree hook is called at delivery")
	_send_raw(_rt(a), "HookNode", "h2")
	remove_child(hook)  # detached before delivery
	var before: Dictionary = s.get_stats()
	s.tick_now()
	assert_eq(_labels("hook"), ["HookNode"], "a hook outside the tree is not called")
	assert_eq(_delta(s, before, "dropped_hooks"), 1, "and the skip is counted")
	hook.free()

# ── pause and global time ────────────────────────────────────────────────────────────────────────────────────────

func test_paused_runtime_waits_and_keeps_its_messages():
	var s = await _fresh_scheduler()
	var sender := _sender()
	sender.process_mode = Node.PROCESS_MODE_ALWAYS
	var paused_receiver := _receiver("PausedReceiver")
	var live_receiver := _receiver("LiveReceiver")
	live_receiver.process_mode = Node.PROCESS_MODE_ALWAYS
	add_child_autofree(sender)
	add_child_autofree(paused_receiver)
	add_child_autofree(live_receiver)
	get_tree().paused = true
	for i in 4:
		s.tick_now()
	assert_gt(_heard(live_receiver), 0.0, "a PROCESS_MODE_ALWAYS runtime keeps ticking while the tree is paused")
	assert_eq(_heard(paused_receiver), 0.0, "a pausable runtime does not tick while paused")
	get_tree().paused = false
	s.tick_now()
	assert_gt(_heard(paused_receiver), 0.0, "after unpause it runs and hears the messages it was sent")

func _global_elapsed_after_one_tick(runtime_count: int, paused: bool) -> float:
	var globals = get_tree().root.get_node_or_null("GDLinkGlobals")
	var s = await _fresh_scheduler()
	var hosts := []
	for i in runtime_count:
		var h := _receiver("R%d" % i)
		add_child(h)
		hosts.append(h)
	globals.global_variables["sched_timer"] = {"type": "Timer", "value": {"running": true, "paused": false,
		"elapsed_seconds": 0.0, "mode": "Count Up"}}
	get_tree().paused = paused
	s.tick_now(0.5)
	get_tree().paused = false
	var elapsed := float(globals.global_variables["sched_timer"]["value"]["elapsed_seconds"])
	globals.global_variables.erase("sched_timer")
	for h in hosts:
		h.free()
	return elapsed

func test_global_timer_advances_once_per_tick_with_1_2_and_5_runtimes():
	if get_tree().root.get_node_or_null("GDLinkGlobals") == null:
		pending("GDLinkGlobals autoload not present in this run")
		return
	for n in [1, 2, 5]:
		assert_almost_eq(await _global_elapsed_after_one_tick(n, false), 0.5, 0.0001,
			"%d runtime(s), one tick: the global timer advanced once" % n)

func test_global_timer_freezes_while_the_tree_is_paused():
	if get_tree().root.get_node_or_null("GDLinkGlobals") == null:
		pending("GDLinkGlobals autoload not present in this run")
		return
	assert_almost_eq(await _global_elapsed_after_one_tick(1, true), 0.0, 0.0001,
		"global time follows the GDLinkGlobals pause state, as its per-frame update did")

# ── clock ────────────────────────────────────────────────────────────────────────────────────────────────────────

func test_accumulator_halves_catch_up_cap_and_continuation():
	var s = await _fresh_scheduler()
	var period: float = 1.0 / s.get_tick_rate()
	var n: int = s.advance_clock(period * 0.5) + s.advance_clock(period * 0.5)
	assert_eq(n, 1, "two half periods make one tick")
	var before: Dictionary = s.get_stats()
	assert_eq(s.advance_clock(period * 10.0), 4, "a 10-period backlog runs at most 4 catch-up ticks")
	assert_eq(_delta(s, before, "dropped_time_ticks"), 6, "and drops (and counts) the other 6 periods")
	assert_eq(s.advance_clock(period), 1, "the clock continues normally after the drop")
	assert_eq(s.advance_clock(0.0), 0, "no time, no tick")

func test_tick_rate_validation():
	assert_eq(GDLinkScheduler.validate_tick_rate(120), 120.0)
	assert_eq(GDLinkScheduler.validate_tick_rate(30.0), 30.0)
	for bad in [0, -5, 0.5, 5000, NAN, INF, "60", null]:
		assert_eq(GDLinkScheduler.validate_tick_rate(bad), 60.0, "invalid rate %s falls back to 60" % str(bad))

func test_tick_now_inside_a_tick_is_rejected():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	add_child_autofree(a)
	GDLinkScheduler.register_runtime(_rt(a))
	var results := []
	_rt(a).on_tick = func(_n): results.append(s.tick_now())
	var before: Dictionary = s.get_stats()
	assert_true(s.tick_now())
	assert_eq(results, [false], "a nested tick_now returns false")
	assert_eq(_delta(s, before, "ticks"), 1, "only the outer tick ran")
	assert_eq(_delta(s, before, "rejected_reentrant"), 1)
	assert_engine_error("tick_now() was called during a tick", "the rejection is reported once")
	GDLinkScheduler.unregister_runtime(_rt(a))

# ── limits and stats ─────────────────────────────────────────────────────────────────────────────────────────────

func _sent_and_size_drops(body: String) -> Array:
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	add_child(a)
	var before: Dictionary = s.get_stats()
	_send_raw(_rt(a), "Host_A", body)
	var out := [_delta(s, before, "sent"), _delta(s, before, "dropped_size")]
	a.free()
	return out

func test_text_limit_is_4096_code_points():
	assert_eq(await _sent_and_size_drops("x".repeat(4096)), [1, 0], "4,096 characters are accepted")
	assert_eq(await _sent_and_size_drops("x".repeat(4097)), [0, 1], "4,097 are dropped and counted")
	assert_engine_error("longer than 4096 characters was dropped", "the drop is reported")
	assert_eq(await _sent_and_size_drops("é".repeat(4096)), [1, 0], "the limit counts code points, not UTF-8 bytes")

func test_inbox_of_a_paused_runtime_is_bounded():
	var s = await _fresh_scheduler()
	var a := _trace_host("A")
	var b := _trace_host("B")
	add_child_autofree(a)
	add_child_autofree(b)
	GDLinkScheduler.register_runtime(_rt(b))
	b.process_mode = Node.PROCESS_MODE_DISABLED  # never runs, so its inbox never drains
	for i in 300:
		_send_raw(_rt(a), "Host_B", "m%d" % i)
	var before: Dictionary = s.get_stats()
	s.tick_now()
	assert_eq(_rt(b).inbox.size(), 256, "a runtime holds at most 256 undelivered messages")
	assert_eq(_delta(s, before, "dropped_inbox"), 44, "the rest are dropped and counted")
	assert_eq(_rt(b).inbox[0], "m0", "in send order")
	assert_engine_error("256 undelivered messages", "one warning for the whole overflow (throttled)")
	GDLinkScheduler.unregister_runtime(_rt(b))

func test_scheduler_reports_stats():
	var s = await _fresh_scheduler()
	add_child_autofree(_sender())
	var before: Dictionary = s.get_stats()
	s.tick_now()
	var after: Dictionary = s.get_stats()
	assert_eq(int(after.ticks), int(before.ticks) + 1)
	assert_true(int(after.runtimes) >= 1)
	var configured_rate := float(ProjectSettings.get_setting("gdlink/runtime/logic_tick_rate", 60.0))
	assert_eq(float(after.tick_rate), configured_rate)
	for key in ["sent", "queued", "delivered", "hook_calls", "dropped_size", "dropped_queue", "dropped_inbox",
			"dropped_freed", "dropped_inactive", "dropped_hooks", "rejected_reentrant", "dropped_time_ticks"]:
		assert_true(after.has(key), "stats report %s" % key)
