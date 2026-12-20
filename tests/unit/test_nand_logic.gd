extends GutTest

## test_nand_logic.gd
## Tests: NAND/NOR gates must fire when inputs are false (false-pulse coverage).
## Verifies the native gate evaluation. (The script runtime's false-pulse bypass map was never read by the native
## pipeline and left with the script in GDLink 2.0 step 5e, decision D5e-1; its tests went with it.)

var RuntimeCompat = load("res://tests/unit/helpers/runtime_compat.gd")
var runtime: Node
var test_parent: Node3D
var _gate_class_map := {
	"NAND": "NandGate",
	"NOR": "NorGate"
}

func before_each():
	test_parent = Node3D.new()
	test_parent.name = "TestParent"
	add_child(test_parent)

	runtime = RuntimeCompat.new()
	runtime.name = "GDLinkRuntime"
	test_parent.add_child(runtime)

	test_parent.set_meta("logic_bricks_data", GDLinkGraph.from_records([], [], {}).graph)
	test_parent.set_meta("local_variables", {})

func after_each():
	if is_instance_valid(runtime):
		runtime.queue_free()
	if is_instance_valid(test_parent):
		test_parent.queue_free()
	await get_tree().process_frame

# ==============================================================================
# GATE EVALUATION TESTS (Pure Logic)
# ==============================================================================

func test_nand_all_true_returns_false():
	"""NAND(true, true) = false"""
	var result = _evaluate_gate_truth_table("NAND", [true, true])
	assert_false(result, "NAND(true, true) should be false")

func test_nand_one_false_returns_true():
	"""NAND(true, false) = true"""
	var result = _evaluate_gate_truth_table("NAND", [true, false])
	assert_true(result, "NAND(true, false) should be true")

func test_nand_all_false_returns_true():
	"""NAND(false, false) = true"""
	var result = _evaluate_gate_truth_table("NAND", [false, false])
	assert_true(result, "NAND(false, false) should be true")

func test_nor_all_false_returns_true():
	"""NOR(false, false) = true"""
	var result = _evaluate_gate_truth_table("NOR", [false, false])
	assert_true(result, "NOR(false, false) should be true")

func test_nor_one_true_returns_false():
	"""NOR(true, false) = false"""
	var result = _evaluate_gate_truth_table("NOR", [true, false])
	assert_false(result, "NOR(true, false) should be false")

func _evaluate_gate_truth_table(gate_type: String, inputs: Array) -> bool:
	var gate_class: String = _gate_class_map.get(gate_type, "")
	assert_true(not gate_class.is_empty(), "Unknown gate type: %s" % gate_type)
	assert_true(ClassDB.class_exists(gate_class), "%s class should exist (C++ gate registered)" % gate_class)

	var gate = ClassDB.instantiate(gate_class)
	assert_true(gate != null, "Failed to instantiate %s" % gate_class)

	var result = gate.evaluate(inputs)
	if gate is Object:
		gate.queue_free()
	return result
