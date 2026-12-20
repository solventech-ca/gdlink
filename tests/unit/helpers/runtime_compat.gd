extends GDLinkRuntime
class_name GDLinkRuntimeCompat

const NativeAdapter = preload("res://tests/unit/helpers/native_runtime_adapter.gd")

var _adapter: NativeRuntimeAdapter
var _cached_listener_signature: PackedByteArray = PackedByteArray()
var _cached_listener_name: String = ""

func _ensure_adapter() -> void:
	if _adapter:
		_update_adapter_host()
		return
	_adapter = NativeAdapter.new()
	_adapter.use_existing_runtime(self)
	add_child(_adapter)
	_update_adapter_host()

func _update_adapter_host() -> void:
	var host := get_parent()
	if host:
		_adapter.set_host(host)
	else:
		push_warning("GDLinkRuntimeCompat requires a parent node before executing tests.")

func _backup_host_meta() -> Dictionary:
	var parent := get_parent()
	if not parent:
		return {}
	var backup := {}
	if parent.has_meta("logic_bricks_data"):
		var value = parent.get_meta("logic_bricks_data")
		if value is Dictionary or value is Array:
			backup["logic_bricks_data"] = value.duplicate(true)
		else:
			backup["logic_bricks_data"] = value
	return backup

func _restore_host_meta(backup: Dictionary) -> void:
	var parent := get_parent()
	if not parent:
		return
	if backup.has("logic_bricks_data"):
		parent.set_meta("logic_bricks_data", backup["logic_bricks_data"])
	elif parent.has_meta("logic_bricks_data"):
		parent.remove_meta("logic_bricks_data")

func evaluate_listener(listener: Dictionary) -> bool:
	var normalized := _normalize_brick(listener, "Listener", listener.get("name", "Listener_%d" % listener.hash()))
	var saved_messages := received_messages.duplicate(true)
	_ensure_adapter()
	var backup := _backup_host_meta()
	var signature := var_to_bytes(normalized)
	if signature != _cached_listener_signature or _cached_listener_name == "":
		var sink := {
			"name": "__compat_sink",
			"category": "Executor",
			"brick_type": "PRINT",
			"enabled": false,
			"properties": {"message": ""}
		}
		_adapter.setup_bricks(
			[normalized, sink],
			[{"from_brick": normalized["name"], "to_brick": sink["name"]}],
			_extract_local_variables(),
			_extract_global_variables()
		)
		_cached_listener_signature = signature
		_cached_listener_name = normalized.get("name")
	_adapter.set_messages(saved_messages)
	_adapter.run_ticks()
	received_messages = saved_messages
	var result := _read_listener_pulse(_cached_listener_name)
	_restore_host_meta(backup)
	return result

func execute_executor(executor: Dictionary, brick_id: String = "") -> void:
	var exec_name: String = str(executor.get("name", brick_id if brick_id != "" else "Executor_%d" % executor.hash()))
	var exec_brick := _normalize_brick(executor, "Executor", exec_name)
	var auto_listener := {
		"name": "__compat_listener",
		"category": "Listener",
		"brick_type": "Always",
		"enabled": true,
		"properties": {"use_pulse_mode": false}
	}
	_ensure_adapter()
	var backup := _backup_host_meta()
	_adapter.setup_bricks(
		[auto_listener, exec_brick],
		[{"from_brick": auto_listener["name"], "to_brick": exec_brick["name"]}],
		_extract_local_variables(),
		_extract_global_variables()
	)
	_adapter.run_ticks()
	_restore_host_meta(backup)
	_reset_listener_cache()

func trigger_connected_bricks(listener_id: String, triggered: bool) -> void:
	if brick_data.is_empty():
		return
	var bricks := []
	for id in brick_data.keys():
		var entry: Dictionary = brick_data[id]
		bricks.append(_normalize_brick(entry, _infer_category(entry), id))
	_adapter_or_create()
	var backup := _backup_host_meta()
	_adapter.setup_bricks(bricks, connections, _extract_local_variables(), _extract_global_variables())
	if triggered:
		_adapter.run_ticks()
	_restore_host_meta(backup)
	_reset_listener_cache()

func _adapter_or_create() -> void:
	if not _adapter:
		_adapter = NativeAdapter.new()
		_adapter.use_existing_runtime(self)
		add_child(_adapter)
	_update_adapter_host()

func _normalize_brick(source: Dictionary, fallback_category: String, fallback_name: String = "") -> Dictionary:
	var clone := source.duplicate(true)
	if fallback_name == "":
		fallback_name = "brick_%d" % clone.hash()
	var name: String = str(clone.get("name", clone.get("id", fallback_name)))
	clone["name"] = name
	var category := str(clone.get("category", clone.get("type", fallback_category)))
	if category == "":
		category = fallback_category
	category = category.capitalize()
	clone["category"] = category
	if not clone.has("brick_type"):
		clone["brick_type"] = clone.get("type", "")
	if not clone.has("properties"):
		clone["properties"] = {}
	if not clone.has("enabled"):
		clone["enabled"] = true
	clone["state_mask"] = int(clone.get("state_mask", 1))
	return clone

func _infer_category(entry: Dictionary) -> String:
	var category := str(entry.get("category", entry.get("type", "")))
	if category == "":
		return "Listener"
	category = category.capitalize()
	if category in ["Listener", "Gate", "Executor"]:
		return category
	return "Listener"

func _extract_local_variables() -> Dictionary:
	var parent := get_parent()
	if parent and parent.has_meta("local_variables"):
		var lv = parent.get_meta("local_variables")
		if lv is Dictionary:
			return lv.duplicate(true)
	return {}

func _extract_global_variables() -> Dictionary:
	return {}  # GDLinkGlobals already exists inside the scene tree

func _reset_listener_cache() -> void:
	_cached_listener_signature = PackedByteArray()
	_cached_listener_name = ""

func _read_listener_pulse(listener_id: String) -> bool:
	if listener_id == "":
		return false
	if cpp_bricks_map.has(listener_id):
		var native_listener = cpp_bricks_map[listener_id]
		if native_listener and native_listener.has_method("has_positive_pulse"):
			return native_listener.has_positive_pulse()
		if native_listener and native_listener.has_method("get_state"):
			var state_value = native_listener.get_state()
			var active_states = _get_native_active_states()
			return state_value in active_states
	return false

func _get_native_active_states() -> Array:
	if ClassDB.class_exists("LogicBrick"):
		var state_active = ClassDB.class_get_integer_constant("LogicBrick", "STATE_ACTIVE")
		var state_pulse = ClassDB.class_get_integer_constant("LogicBrick", "STATE_PULSE_POSITIVE")
		return [state_active, state_pulse]
	return [1, 2]  # Fallback values (STATE_ACTIVE=1, STATE_PULSE_POSITIVE=2)
