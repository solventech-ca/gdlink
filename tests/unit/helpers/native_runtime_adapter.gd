extends Node
class_name NativeRuntimeAdapter

const GlobalVariablesManager = preload("res://addons/gdlink/editor/global_variables_manager.gd")

var host_node: Node
var runtime: Node
var _owns_host: bool = false
var _runtime_override: bool = false

func _ready() -> void:
	if not host_node:
		_attach_default_host()

func _attach_default_host() -> void:
	if host_node or _runtime_override:
		return
	var default_host := Node3D.new()
	default_host.name = "GDLinkHarnessHost"
	add_child(default_host)
	host_node = default_host
	_owns_host = true
	_mount_runtime()

func use_existing_runtime(existing_runtime: Node) -> void:
	if not existing_runtime:
		return
	runtime = existing_runtime
	_runtime_override = true
	_owns_host = false
	host_node = runtime.get_parent()
	if not host_node:
		push_warning("NativeRuntimeAdapter: runtime must be parented before executing tests.")

func set_host(node: Node) -> void:
	if not node:
		return
	if _owns_host and host_node and host_node != node:
		host_node.queue_free()
		_owns_host = false
	host_node = node
	_mount_runtime()

func _mount_runtime() -> void:
	if runtime and _runtime_override:
		if not host_node:
			host_node = runtime.get_parent()
			if not host_node:
				_attach_default_host()
		if host_node and runtime.get_parent() != host_node:
			host_node.add_child(runtime)
		runtime.stop_runtime()
		return

	if not runtime:
		runtime = ClassDB.instantiate("GDLinkRuntime")
		runtime.name = "GDLinkRuntimeHarness"
	if runtime.get_parent():
		runtime.get_parent().remove_child(runtime)
	if host_node and not host_node.is_inside_tree():
		add_child(host_node)
	if host_node:
		host_node.add_child(runtime)
	runtime.stop_runtime()

func setup_bricks(bricks: Array, connections: Array = [], local_vars: Dictionary = {}, globals: Dictionary = {}) -> void:
	if not host_node:
		if _runtime_override:
			push_warning("NativeRuntimeAdapter requires the runtime to be parented before executing tests.")
			return
		_attach_default_host()
	host_node.set_meta("logic_bricks_data", GDLinkGraph.from_records(bricks, connections, {}).graph)
	host_node.set_meta("local_variables", local_vars.duplicate(true))
	_apply_globals(globals)
	_rebuild_runtime(_array_to_brick_map(bricks), connections)

func _apply_globals(globals: Dictionary) -> void:
	if globals.is_empty():
		return
	var tree := get_tree()
	if not tree:
		return
	var root := tree.get_root()
	if not root:
		return
	var globals_node := root.get_node_or_null("GDLinkGlobals")
	if not globals_node:
		globals_node = GlobalVariablesManager.new()
		globals_node.name = "GDLinkGlobals"
		root.add_child(globals_node)
	for k in globals.keys():
		globals_node.set_variable(k, globals[k])

func _rebuild_runtime(brick_map: Dictionary, connections: Array) -> void:
	if runtime.cpp_manager:
		runtime.cpp_manager.queue_free()
		runtime.cpp_manager = null
	runtime.cpp_bricks_map.clear()
	runtime.brick_data.clear()
	for key in brick_map.keys():
		runtime.brick_data[key] = brick_map[key].duplicate(true)
	runtime.connections.clear()
	for conn in connections:
		runtime.connections.append(conn.duplicate(true))
	runtime.state_mask = 1
	runtime.is_running = true
	runtime._setup_cpp_runtime()
	runtime._initialize_listener_states()
	_stop_runtime_timer()

func _stop_runtime_timer() -> void:
	if runtime.runtime_timer:
		runtime.runtime_timer.stop()

func run_ticks(count: int = 1) -> void:
	if count <= 0:
		return
	if not runtime.runtime_timer:
		_attach_runtime_timer_stub()
	for i in range(count):
		runtime.is_running = true
		runtime._execute_bricks()

func _attach_runtime_timer_stub() -> void:
	var timer := Timer.new()
	timer.name = "RuntimeTimer"
	timer.wait_time = 1.0 / runtime.logic_tick_rate if runtime.logic_tick_rate > 0 else 1.0 / 60.0
	timer.process_callback = Timer.TIMER_PROCESS_PHYSICS
	timer.timeout.connect(runtime._execute_bricks)
	runtime.add_child(timer)
	runtime.runtime_timer = timer
	runtime._tick_delta = timer.wait_time
	timer.stop()

func append_message(message: Dictionary) -> void:
	runtime._incoming_messages.append(message)

func set_messages(messages: Array) -> void:
	if not runtime:
		return
	runtime.received_messages.clear()
	runtime._incoming_messages = messages.duplicate(true)

func get_runtime() -> Node:
	return runtime

func _array_to_brick_map(bricks: Array) -> Dictionary:
	var result := {}
	for brick in bricks:
		var entry: Dictionary = brick.duplicate(true)
		var key: String = str(entry.get("name", entry.get("id", "")))
		if key == "":
			key = "brick_%d" % result.size()
			entry["name"] = key
		result[key] = entry
	return result
