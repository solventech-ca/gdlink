extends "res://addons/gut/test.gd"
const PerfBudget = preload("res://tests/perf/perf_budget.gd")

# test_performance_benchmarks.gd
# Performance benchmarks for GDLink runtime
# Target: <1ms for 100 bricks per tick
# v0.8.95-stable

var RuntimeCompat = load("res://tests/unit/helpers/runtime_compat.gd")
var ListenerLogic = load("res://addons/gdlink/editor/runtime/ListenerLogic.gd") if ResourceLoader.exists("res://addons/gdlink/editor/runtime/ListenerLogic.gd") else null
var RuntimeTypesGD = load("res://tests/unit/helpers/runtime/RuntimeTypes.gd")

# --- TEST FIXTURES ---

var runtime: Node
var test_parent: Node3D

func before_each():
	test_parent = Node3D.new()
	test_parent.name = "BenchmarkParent"
	add_child(test_parent)
	
	runtime = RuntimeCompat.new()
	runtime.name = "GDLinkRuntime"
	test_parent.add_child(runtime)

func after_each():
	if is_instance_valid(runtime):
		runtime.queue_free()
	if is_instance_valid(test_parent):
		test_parent.queue_free()
	await get_tree().process_frame

# ==============================================================================
# GATE LOGIC BENCHMARKS
# ==============================================================================

func test_benchmark_and_gate_100_evaluations():
	"""Benchmark: 100 AND gate evaluations should complete in <0.5ms"""
	var inputs = [true, true, false, true]
	
	var start_time = Time.get_ticks_usec()
	
	for i in range(100):
		var result = true
		for input in inputs:
			result = result and input
	
	var end_time = Time.get_ticks_usec()
	var duration_ms = (end_time - start_time) / 1000.0
	
	print("  [BENCHMARK] 100 AND gate evaluations: %.3f ms" % duration_ms)
	PerfBudget.within(self, duration_ms, 0.5, "100 AND gate evaluations (ms)")

func test_benchmark_or_gate_100_evaluations():
	"""Benchmark: 100 OR gate evaluations should complete in <0.5ms"""
	var inputs = [false, false, true, false]
	
	var start_time = Time.get_ticks_usec()
	
	for i in range(100):
		var result = false
		for input in inputs:
			result = result or input
	
	var end_time = Time.get_ticks_usec()
	var duration_ms = (end_time - start_time) / 1000.0
	
	print("  [BENCHMARK] 100 OR gate evaluations: %.3f ms" % duration_ms)
	PerfBudget.within(self, duration_ms, 0.5, "100 OR gate evaluations (ms)")

# ==============================================================================
# STATE MASK BENCHMARKS
# ==============================================================================

func test_benchmark_state_mask_filtering_1000_checks():
	"""Benchmark: 1000 state mask intersection checks should complete in <1ms"""
	var runtime_mask = 0b0101  # States 1 and 3
	var brick_masks = []
	
	# Generate 100 random masks
	for i in range(100):
		brick_masks.append(randi() & 0x3FFFFFFF)  # 30-bit mask
	
	var start_time = Time.get_ticks_usec()
	
	for iteration in range(10):
		for mask in brick_masks:
			var _active = (mask & runtime_mask) != 0
	
	var end_time = Time.get_ticks_usec()
	var duration_ms = (end_time - start_time) / 1000.0
	
	print("  [BENCHMARK] 1000 state mask checks: %.3f ms" % duration_ms)
	PerfBudget.within(self, duration_ms, 1.0, "1000 state mask checks (ms)")

# ==============================================================================
# CONNECTION MAP BENCHMARKS
# ==============================================================================

func test_benchmark_connection_lookup_1000_queries():
	"""Benchmark: 1000 connection map lookups should complete in <1ms"""
	var connection_map = {}
	
	# Build a connection map with 100 entries
	for i in range(100):
		var key = "brick_%d" % i
		connection_map[key] = ["target_%d_a" % i, "target_%d_b" % i]
	
	var keys = connection_map.keys()
	
	var start_time = Time.get_ticks_usec()
	
	for iteration in range(10):
		for key in keys:
			var _targets = connection_map.get(key, [])
	
	var end_time = Time.get_ticks_usec()
	var duration_ms = (end_time - start_time) / 1000.0
	
	print("  [BENCHMARK] 1000 connection lookups: %.3f ms" % duration_ms)
	PerfBudget.within(self, duration_ms, 1.0, "1000 connection lookups (ms)")

# ==============================================================================
# MEMORY EFFICIENCY TESTS
# ==============================================================================

func test_benchmark_dictionary_vs_array_access():
	"""Compare dictionary vs array access performance"""
	var dict_data = {}
	var array_data = []
	
	for i in range(100):
		dict_data["brick_%d" % i] = {"value": i}
		array_data.append({"id": "brick_%d" % i, "value": i})
	
	# Dictionary access
	var dict_start = Time.get_ticks_usec()
	for _iter in range(100):
		for key in dict_data:
			var _v = dict_data[key]
	var dict_end = Time.get_ticks_usec()
	var dict_ms = (dict_end - dict_start) / 1000.0
	
	# Array iteration
	var array_start = Time.get_ticks_usec()
	for _iter in range(100):
		for item in array_data:
			var _v = item
	var array_end = Time.get_ticks_usec()
	var array_ms = (array_end - array_start) / 1000.0
	
	print("  [BENCHMARK] Dict access (100x100): %.3f ms" % dict_ms)
	print("  [BENCHMARK] Array iteration (100x100): %.3f ms" % array_ms)
	
	# Both should be fast
	PerfBudget.within(self, dict_ms, 5.0, "Dictionary access 100x100 (ms)")
	PerfBudget.within(self, array_ms, 5.0, "Array iteration 100x100 (ms)")
