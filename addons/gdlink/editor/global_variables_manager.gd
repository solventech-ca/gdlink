@tool
extends Node

## Global Variables Manager for GDLink
## Provides a singleton to store and access global properties at runtime
const VariableTypes = preload("res://addons/gdlink/editor/variables/variable_types.gd")
const TIMER_TYPE := VariableTypes.TIMER
const TIMER_DEFAULT_DURATION := VariableTypes.TIMER_DEFAULT_DURATION
const RESERVED_RUNTIME_VARIABLES := {
	"_system_time": true,
	"_device_info": true,
	"_motion": true
}

# Dictionary to store global variables: { "var_name": { "type": "Float", "value": 0.0 } }
var global_variables: Dictionary = {}

# Signal emitted when a variable changes
signal variable_changed(var_name: String, new_value: Variant)

static func make_timer_value(timer_mode: String = "Count Up", duration_seconds: float = TIMER_DEFAULT_DURATION,
		format: String = "MM:SS") -> Dictionary:
	return {"type": TIMER_TYPE, "value": VariableTypes.make_timer(timer_mode, duration_seconds, format)}

static func normalize_timer_value(value: Variant, timer_mode: String = "Count Up",
		duration_seconds: float = TIMER_DEFAULT_DURATION) -> Dictionary:
	return VariableTypes.normalize_timer(value, timer_mode, duration_seconds)

func _ready():
	# Load variables from project settings
	load_from_project_settings()
	_publish_device_info()
	set_process(true)

func _publish_device_info() -> void:
	# Reserved Global Dictionary describing the runtime host. Read-only from
	# bricks (Variable listener -> dict subfield, Label token interpolation).
	# Populated once on _ready; never overwritten by user data.
	var info := {
		"platform": OS.get_name(),
		"model": OS.get_model_name(),
		"distribution": OS.get_distribution_name(),
		"locale": OS.get_locale(),
		"processor_name": OS.get_processor_name(),
		"processor_count": OS.get_processor_count(),
		"memory_mb": int(OS.get_static_memory_usage() / (1024 * 1024)),
		"video_adapter": RenderingServer.get_video_adapter_name() if Engine.has_singleton("RenderingServer") else "unknown",
		"screen_dpi": DisplayServer.screen_get_dpi(),
		"screen_size": DisplayServer.screen_get_size(),
		"can_vibrate_handheld": OS.has_feature("mobile") or OS.has_feature("web"),
		"is_mobile_class": OS.has_feature("mobile") or _looks_like_mobile_web(),
		"is_web": OS.has_feature("web"),
		"is_touchscreen": DisplayServer.is_touchscreen_available(),
		"summary": "%s %s (%s)" % [OS.get_name(), OS.get_model_name(), OS.get_distribution_name()],
	}
	global_variables["_device_info"] = {"type": "DeviceInfo", "value": info}

static func _looks_like_mobile_web() -> bool:
	# Heuristic: a web export running on a touchscreen with a small screen is
	# almost certainly a phone or tablet. We can't read User-Agent from
	# Godot without JavaScriptBridge, but feature flags + viewport size get
	# us 95% of the way there.
	if not OS.has_feature("web"):
		return false
	if DisplayServer.is_touchscreen_available():
		return true
	var size = DisplayServer.screen_get_size()
	return size.x > 0 and size.x < 900

func _process(delta: float) -> void:
	# GDLink 2.0: while the shared GDLinkScheduler runs, it advances global Timers once per logic tick
	# (advance_global_timers). Without it (editor tools, no runtime yet) they advance once per frame here.
	if not (ClassDB.class_exists("GDLinkScheduler") and GDLinkScheduler.is_active()):
		advance_global_timers(delta)
	_publish_system_time()

## Advance running Global Timer variables by delta (once per shared tick; never once per runtime).
func advance_global_timers(delta: float) -> void:
	for var_name in global_variables.keys():
		var entry = global_variables.get(var_name, {})
		if not (entry is Dictionary) or str(entry.get("type", "")) != TIMER_TYPE:
			continue
		var timer_value = entry.get("value", {})
		if not (timer_value is Dictionary):
			continue
		if bool(timer_value.get("running", false)) and not bool(timer_value.get("paused", false)):
			timer_value["elapsed_seconds"] = max(float(timer_value.get("elapsed_seconds", 0.0)) + delta, 0.0)
			if str(timer_value.get("mode", "Count Up")) == "Count Down":
				var duration_seconds := max(float(timer_value.get("duration_seconds", 0.0)), 0.0)
				if float(timer_value.get("elapsed_seconds", 0.0)) >= duration_seconds:
					timer_value["elapsed_seconds"] = duration_seconds
					timer_value["running"] = false
					timer_value["paused"] = false
			entry["value"] = timer_value
			global_variables[var_name] = entry

func _publish_system_time() -> void:
	# Publish read-only _system_time Dictionary every frame so Variable listener
	# (and any other brick) can read wall-clock fields directly. Reserved name.
	var dt: Dictionary = Time.get_datetime_dict_from_system(false)
	var hour := int(dt.get("hour", 0))
	var minute := int(dt.get("minute", 0))
	var second := int(dt.get("second", 0))
	var year := int(dt.get("year", 0))
	var month := int(dt.get("month", 0))
	var day := int(dt.get("day", 0))
	var formatted := "%04d-%02d-%02d %02d:%02d:%02d" % [year, month, day, hour, minute, second]
	var sys_time := {
		"unix_time": Time.get_unix_time_from_system(),
		"year": year, "month": month, "day": day,
		"hour": hour, "minute": minute, "second": second,
		"formatted": formatted,
		"hms": "%02d:%02d:%02d" % [hour, minute, second],
		"hm": "%02d:%02d" % [hour, minute]
	}
	# Write directly (bypass set_variable) — this is a runtime-published value, no persistence.
	if not global_variables.has("_system_time"):
		global_variables["_system_time"] = {"type": "SystemTime", "value": sys_time}
	else:
		global_variables["_system_time"]["value"] = sys_time

	# Publish read-only _motion Dictionary every frame so bricks can react to
	# phone/handheld sensors. On platforms without sensors (desktop / most
	# browsers) these read as (0, 0, 0). iOS web requires the user to grant
	# motion permission via DeviceMotionEvent.requestPermission() — without
	# that opt-in these stay zero even on a real iPhone.
	var accel: Vector3 = Input.get_accelerometer()
	var gravity_vec: Vector3 = Input.get_gravity()
	var gyro: Vector3 = Input.get_gyroscope()
	var magnet: Vector3 = Input.get_magnetometer()
	var motion := {
		"accelerometer": accel,
		"gravity": gravity_vec,
		"gyroscope": gyro,
		"magnetometer": magnet,
		"accel_magnitude": accel.length(),
		"gyro_magnitude": gyro.length(),
		"has_signal": accel.length_squared() > 0.0001 or gyro.length_squared() > 0.0001,
	}
	if not global_variables.has("_motion"):
		global_variables["_motion"] = {"type": "Motion", "value": motion}
	else:
		global_variables["_motion"]["value"] = motion

## Load global variables from ProjectSettings
func load_from_project_settings():
	if ProjectSettings.has_setting("gdlink/global_variables"):
		var saved_vars = ProjectSettings.get_setting("gdlink/global_variables")
		if saved_vars is Dictionary:
			global_variables = saved_vars.duplicate(true)
			_strip_reserved_runtime_variables(global_variables)

## Save global variables to ProjectSettings
func save_to_project_settings():
	ProjectSettings.set_setting("gdlink/global_variables", _persistent_global_variables())
	ProjectSettings.save()

static func _strip_reserved_runtime_variables(vars: Dictionary) -> void:
	for var_name in RESERVED_RUNTIME_VARIABLES.keys():
		if vars.has(var_name):
			vars.erase(var_name)

func _persistent_global_variables() -> Dictionary:
	var persistent := global_variables.duplicate(true)
	_strip_reserved_runtime_variables(persistent)
	return persistent

## Set a global variable value. Enforces min/max if defined on the variable.
func set_variable(var_name: String, value: Variant):
	if not global_variables.has(var_name):
		# Auto-create the variable if it doesn't exist
		var type_map = {
			TYPE_BOOL: "Boolean",
			TYPE_INT: "Int",
			TYPE_FLOAT: "Float",
			TYPE_STRING: "String",
			TYPE_VECTOR2: "Vector2",
			TYPE_VECTOR3: "Vector3",
			TYPE_TRANSFORM2D: "Transform2D",
			TYPE_TRANSFORM3D: "Transform3D",
			TYPE_COLOR: "Color"
		}
		var v_type = typeof(value)
		var type_str = type_map.get(v_type, "String")
		create_variable(var_name, type_str, value, false)
		return

	# Enforce min/max at the variable level so ANY brick writing
	# this variable respects the constraint — no per-brick re-implementation needed.
	var entry = global_variables[var_name]
	if entry.get("type", "") == TIMER_TYPE:
		value = normalize_timer_value(value)
	if (value is float or value is int):
		if entry.has("min"):
			value = max(float(entry["min"]), float(value))
		if entry.has("max"):
			value = min(float(entry["max"]), float(value))
		if value is float and entry.get("type", "Float") == "Integer":
			value = int(value)

	global_variables[var_name]["value"] = value
	variable_changed.emit(var_name, value)

## Get a global variable value
func get_variable(var_name: String) -> Variant:
	if not global_variables.has(var_name):
		return null

	return global_variables[var_name].get("value", null)

## Check if a global variable exists
func has_variable(var_name: String) -> bool:
	return global_variables.has(var_name)

## Create a new global variable with optional min/max constraints.
func create_variable(var_name: String, var_type: String, default_value: Variant, persist: bool = true,
		min_val: Variant = null, max_val: Variant = null):
	var entry: Dictionary = {
		"type": var_type,
		"value": normalize_timer_value(default_value) if var_type == TIMER_TYPE else default_value
	}
	if min_val != null: entry["min"] = min_val
	if max_val != null: entry["max"] = max_val
	global_variables[var_name] = entry
	if persist:
		save_to_project_settings()

func set_constraints(var_name: String, min_val: Variant = null, max_val: Variant = null, persist: bool = true):
	if not global_variables.has(var_name):
		return
	var entry = global_variables[var_name]
	if min_val == null and entry.has("min"):
		entry.erase("min")
	elif min_val != null:
		entry["min"] = min_val
	if max_val == null and entry.has("max"):
		entry.erase("max")
	elif max_val != null:
		entry["max"] = max_val
	if persist:
		save_to_project_settings()

func get_constraints(var_name: String) -> Dictionary:
	if not global_variables.has(var_name):
		return {}
	var entry = global_variables[var_name]
	var result := {}
	if entry.has("min"):
		result["min"] = entry["min"]
	if entry.has("max"):
		result["max"] = entry["max"]
	return result

## Delete a global variable
func delete_variable(var_name: String):
	if global_variables.has(var_name):
		global_variables.erase(var_name)
		save_to_project_settings()

## Get all global variables
func get_all_variables() -> Dictionary:
	return global_variables.duplicate(true)

