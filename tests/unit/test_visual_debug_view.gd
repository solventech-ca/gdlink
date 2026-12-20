@tool
extends GutTest
const BrickNode = preload("res://addons/gdlink/editor/bricks/brick_node.gd")

## GDLink 2.0 step 6c-1: VisualDebugView (Visual Debug presentation split out of logic_bricks_editor.gd). Checks the
## module on its own (explicit dependencies, no editor object) and through the editor's forwarded entry points.

const VisualDebugView = preload("res://addons/gdlink/editor/visual_debug_view.gd")
const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")

var _ge: GraphEdit
var _shown := true
var _selected: Array = []

func before_each():
	_ge = GraphEdit.new()
	add_child_autofree(_ge)
	for spec in [["l", "Listener"], ["g", "Gate"], ["p", "Executor"]]:
		var gn := BrickNode.new()
		gn.name = spec[0]
		gn.category = spec[1]
		gn.add_child(Control.new())
		gn.set_slot(0, true, 0, Color.WHITE, true, 0, Color.WHITE)  # one port per side, as BrickFactory bricks
		_ge.add_child(gn)
	_ge.connect_node("l", 0, "g", 0)
	_ge.connect_node("g", 0, "p", 0)
	_shown = true
	_selected = []

func _view():
	var v = VisualDebugView.new()
	v.setup(_ge, null, func(): return _selected, func(): return null, func(): return _shown)
	return v

func test_remote_events_pulse_only_while_enabled_and_shown():
	var v = _view()
	var ev := [{"category": "gate", "event": "passed", "brick_id": "g"},
		{"category": "connection", "event": "flow", "source_brick_id": "l", "target_brick_id": "g"}]
	v.apply_remote_visual_debug_events(ev)
	assert_true(v._remote_vd_pending_bricks.is_empty(), "disabled: remote events are ignored")
	v.visual_debug_enabled = true
	_shown = false
	v.apply_remote_visual_debug_events(ev)
	assert_true(v._remote_vd_pending_bricks.is_empty(), "panel hidden: ignored (no pulse without a decay pass)")
	_shown = true
	v.apply_remote_visual_debug_events(ev)
	assert_eq(v._remote_vd_pending_bricks.keys(), ["g"], "coalesced per brick")
	assert_eq(v._remote_vd_pending_conns.keys(), ["l|g"], "coalesced per connection")
	v.process(0.016)
	assert_true(v._remote_vd_pending_bricks.is_empty(), "flushed once per frame")
	assert_true(v._visual_debug_brick_pulses.has("g"), "the brick pulses")
	for i in 60:
		v.process(0.05)
	assert_false(v._visual_debug_brick_pulses.has("g"), "the pulse decays")
	assert_true(v._visual_debug_original_styles.is_empty(), "original style restored")

func test_session_stop_and_focus():
	var v = _view()
	v.visual_debug_enabled = true
	assert_eq(v.get_visual_debug_focus_bricks(), ["l", "g", "p"], "focus = the shown graph's brick ids")
	v.notify_debug_session_stopped()
	assert_false(v.visual_debug_enabled, "a stopped session turns Visual Debug off")

func test_flow_sweep_design_and_live():
	var v = _view()
	v._flow_sweep_enabled = true
	v._flow_sweep_mode = VisualDebugView.FlowSweepMode.DESIGN
	v._rebuild_flow_sweep_design_preview()
	assert_eq(v._flow_sweep_queue.size(), 5, "design preview l -> g -> p")
	v.invalidate_flow_sweep()
	assert_true(v._flow_sweep_queue.is_empty() and v._flow_sweep_design_dirty, "invalidation clears and marks the preview")
	v._flow_sweep_mode = VisualDebugView.FlowSweepMode.LIVE
	v.visual_debug_enabled = true
	v.apply_remote_visual_debug_events([{"category": "listener", "event": "fired", "brick_id": "l", "tick": 3},
		{"category": "listener", "event": "evaluated", "brick_id": "l", "tick": 3},
		{"category": "gate", "event": "blocked", "brick_id": "g", "tick": 3}])
	var statuses := []
	for bucket in v._flow_sweep_queue:
		for step in bucket:
			statuses.append("%s:%s" % [step.source, step.status])
	assert_eq(statuses, ["live:fired", "live:blocked"], "live steps from fired / blocked events only")

func test_editor_forwards_to_the_view():
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	await get_tree().process_frame
	assert_not_null(editor.visual_debug, "the editor owns a VisualDebugView")
	editor.visual_debug_enabled = true
	assert_true(editor.visual_debug.visual_debug_enabled, "visual_debug_enabled is the view's flag")
	assert_true(bool(editor.get("visual_debug_enabled")), "GDLinkDebuggerPlugin reads it through get()")
	editor.notify_debug_session_stopped()
	assert_false(editor.visual_debug_enabled, "session stop forwarded")
	for m in ["apply_remote_visual_debug_events", "notify_debug_session_stopped", "get_visual_debug_focus_bricks", "_notify_visual_debug_focus_changed"]:
		assert_true(editor.has_method(m), "editor entry point %s" % m)
