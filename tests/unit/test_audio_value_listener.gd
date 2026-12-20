extends "res://addons/gut/test.gd"

const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")
const BrickFactory = preload("res://addons/gdlink/editor/bricks/brick_factory.gd")

func _fixture() -> Dictionary:
	var host := Node2D.new()
	host.name = "AudioValueHost"
	var runtime := Node.new()
	runtime.name = "GDLinkRuntime"
	var manager = ClassDB.instantiate("LogicBrickManager")
	var listener = ClassDB.instantiate("AudioValueListener")
	add_child(host)
	host.add_child(runtime)
	runtime.add_child(manager)
	manager.add_child(listener)
	return {"host": host, "runtime": runtime, "manager": manager, "listener": listener}

func test_audio_value_is_catalog_visible():
	assert_true(ClassDB.class_exists("AudioValueListener"), "Native Audio Value Listener must be registered")
	assert_true(BrickCatalog.get_brick_types_layout()["Listener"].has("Audio Value"), "Listener menu must offer Audio Value")
	assert_true(BrickCatalog.get_brick_categories_layout()["Listener"]["Input"].has("Audio Value"), "Input menu must offer Audio Value")
	assert_true(BrickCatalog.is_compatible_with_host_context("Audio Value", "Node2D"), "Audio Value must work on 2D hosts")
	assert_true(BrickCatalog.is_compatible_with_host_context("Audio Value", "Control"), "Audio Value must work on UI hosts")
	var factory := BrickFactory.new()
	var props: Dictionary = factory._get_brick_config("Listener", "Audio Value")["properties"]
	assert_eq(props["bus_name"]["default"], "Master")
	assert_eq(props["variable_name"]["default"], "audio_level")
	assert_eq(props["scope"]["default"], "Local")
	assert_eq(props["min_db"]["default"], -60.0)
	assert_eq(props["max_db"]["default"], 0.0)
	assert_eq(props["sensitivity"]["default"], 1.0)
	assert_eq(props["smoothing_seconds"]["default"], 0.15)
	assert_eq(props["threshold"]["default"], 0.05)

func test_missing_bus_writes_zero_and_stays_inactive():
	var fx := _fixture()
	var listener: Node = fx["listener"]
	listener.call("set_property", "bus_name", "__gdlink_missing_bus__")
	listener.call("set_property", "variable_name", "snore_level")
	assert_false(listener.call("evaluate"), "Missing bus must not activate the graph")
	assert_engine_error("Bus '__gdlink_missing_bus__' is unavailable", "The missing bus should warn once")
	assert_eq(fx["host"].get_meta("local_variables", {}).get("snore_level", -1.0), 0.0, "Missing bus must clear the output variable")
	assert_eq(listener.call("get_smoothed_value"), 0.0)
	assert_false(listener.call("evaluate"), "Repeated evaluation must remain inactive")
	fx["host"].free()

func test_master_bus_writes_bounded_level():
	var fx := _fixture()
	var listener: Node = fx["listener"]
	listener.call("set_property", "bus_name", "Master")
	listener.call("set_property", "variable_name", "audio_level")
	listener.call("evaluate")
	var level: float = fx["host"].get_meta("local_variables", {}).get("audio_level", -1.0)
	assert_true(level >= 0.0 and level <= 1.0, "The published audio level must stay normalized")
	fx["host"].free()

func test_missing_bus_writes_zero_to_global_scope():
	var fx := _fixture()
	var listener: Node = fx["listener"]
	listener.call("set_property", "bus_name", "__gdlink_missing_global_bus__")
	listener.call("set_property", "scope", "Global")
	listener.call("set_property", "variable_name", "audio_value_test_global")
	assert_false(listener.call("evaluate"))
	assert_engine_error("Bus '__gdlink_missing_global_bus__' is unavailable")
	assert_eq(GDLinkGlobals.get_variable("audio_value_test_global"), 0.0, "Missing bus must clear the Global output")
	GDLinkGlobals.delete_variable("audio_value_test_global")
	fx["host"].free()
