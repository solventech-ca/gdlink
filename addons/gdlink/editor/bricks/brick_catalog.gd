@tool
extends RefCounted

## BrickCatalog - Central registry for brick types, icons, and colors

# Menus and icons come from each brick's native schema (GDLinkBrickRegistry: menu group, slot, separator, icon).
# Internal-only bricks are simply absent from a build that does not compile them.

static func _registry_call(method: String) -> Dictionary:
	if not ClassDB.class_exists("GDLinkBrickRegistry"):
		return {}
	return ClassDB.class_call_static("GDLinkBrickRegistry", method)

## {category: {group: [brick names and "---"]}} in menu order.
static func get_brick_categories_layout() -> Dictionary:
	return _registry_call("get_menu_layout")

## {category: [brick names, "---" between groups]}.
static func get_brick_types_layout() -> Dictionary:
	return _registry_call("get_flat_menu")

## Editor icon name for a brick, "" if it has none.
static func get_brick_icon(brick_type: String) -> String:
	return str(_info(brick_type).get("icon", ""))

const ICON_FALLBACKS := {
	"Cursor": ["ToolSelect", "Mouse"],
	"ToolSelect": ["ToolSelect", "Cursor", "Mouse"],
	"Camera": ["Camera", "Camera3D", "Camera2D"],
	"Camera3D": ["Camera3D", "Camera", "Camera2D"],
	"Camera2D": ["Camera2D", "Camera", "Camera3D"],
	"Path": ["Curve3D", "Curve2D", "Path3D", "Path2D", "Curve"],
	"Curve3D": ["Curve3D", "Curve2D", "Path3D", "Path2D", "Curve"],
	"Curve2D": ["Curve2D", "Curve3D", "Path2D", "Path3D", "Curve"],
	"Path3D": ["Curve3D", "Path3D", "Curve2D", "Path2D", "Curve"],
	"Path2D": ["Curve2D", "Path2D", "Curve3D", "Path3D", "Curve"],
	"Servo": ["PinJoint3D", "Generic6DOFJoint3D", "NavigationAgent3D", "NavigationAgent2D"],
	"PinJoint3D": ["PinJoint3D", "Generic6DOFJoint3D", "NavigationAgent3D", "NavigationAgent2D"],
	"NavigationAgent3D": ["NavigationAgent3D", "NavigationAgent2D", "PinJoint3D", "NavigationRegion3D",
			"NavigationRegion2D"],
	"NavigationAgent2D": ["NavigationAgent2D", "NavigationAgent3D", "NavigationRegion2D", "NavigationRegion3D"],
	"Light": ["PreviewSun", "OmniLight3D", "PointLight2D", "DirectionalLight3D"],
	"PreviewSun": ["PreviewSun", "OmniLight3D", "PointLight2D", "DirectionalLight3D"],
	"OmniLight3D": ["OmniLight3D", "PreviewSun", "PointLight2D", "DirectionalLight3D", "Light3D", "Light2D"],
	"PointLight2D": ["PointLight2D", "OmniLight3D", "DirectionalLight3D", "Light2D", "Light3D"],
	"Sound": ["AudioStreamPlayer", "AudioStreamPlayer3D", "AudioStreamPlayer2D", "AudioBus"],
	"AudioBus": ["AudioBus", "AudioStreamPlayer", "AudioStreamPlayer2D", "AudioStreamPlayer3D"],
	"AudioStreamPlayer": ["AudioStreamPlayer", "AudioStreamPlayer2D", "AudioStreamPlayer3D", "AudioBus"],
	"AudioStreamPlayer2D": ["AudioStreamPlayer", "AudioStreamPlayer2D", "AudioStreamPlayer3D", "AudioBus"],
	"AudioStreamPlayer3D": ["AudioStreamPlayer", "AudioStreamPlayer3D", "AudioStreamPlayer2D", "AudioBus"]
}

static func get_icon_candidates(icon_key: String) -> Array[String]:
	var candidates: Array[String] = []
	var brick_icon := get_brick_icon(icon_key)
	if not brick_icon.is_empty():
		candidates.append(brick_icon)
	candidates.append(icon_key)
	if ICON_FALLBACKS.has(icon_key):
		for fallback in ICON_FALLBACKS[icon_key]:
			candidates.append(fallback)
	if not brick_icon.is_empty() and ICON_FALLBACKS.has(brick_icon):
		for fallback in ICON_FALLBACKS[brick_icon]:
			candidates.append(fallback)
	var unique: Array[String] = []
	for candidate in candidates:
		if not candidate.is_empty() and not unique.has(candidate):
			unique.append(candidate)
	return unique

static func resolve_editor_icon(gui: Control, icon_key: String) -> Texture2D:
	if not gui:
		return null
	for icon_name in get_icon_candidates(icon_key):
		if gui.has_theme_icon(icon_name, "EditorIcons"):
			return gui.get_theme_icon(icon_name, "EditorIcons")
	return gui.get_theme_icon("Node", "EditorIcons") if gui.has_theme_icon("Node", "EditorIcons") else null

# Color scheme - Grey theme matching addon UI
const COLORS = {
	"Listener": Color("#3C3C3C"),      # Grey (matches COLOR_PANEL)
	"Gate": Color("#3C3C3C"),          # Grey (matches COLOR_PANEL)
	"Executor": Color("#3C3C3C")       # Grey (matches COLOR_PANEL)
}

const HOST_NODE2D := "Node2D"
const HOST_NODE3D := "Node3D"
const HOST_CONTROL := "Control"
const HOST_CAMERA2D := "Camera2D"
const HOST_CAMERA3D := "Camera3D"
const HOST_UNKNOWN := "Unknown"
const SUPPORTED_HOST_CONTEXTS := [HOST_NODE2D, HOST_NODE3D, HOST_CONTROL]

static var _native_metadata = null

# Dimension, host, availability and menu rules live in each brick's native schema (GDLinkBrickRegistry);
# the functions below ask the native layer.

static func _info(brick_type: String, category: String = "") -> Dictionary:
	if not ClassDB.class_exists("GDLinkBrickRegistry"):
		return {}
	return ClassDB.class_call_static("GDLinkBrickRegistry", "get_brick_info", brick_type, category)

static func _get_native_metadata():
	if _native_metadata != null:
		return _native_metadata
	if ClassDB.class_exists("GDLinkEditorMetadata"):
		_native_metadata = ClassDB.instantiate("GDLinkEditorMetadata")
	return _native_metadata

static func get_dimension_classification(brick_type: String) -> String:
	return _get_native_metadata().get_dimension_classification(brick_type)

static func get_host_context_for_node(node: Object) -> String:
	if node is Camera2D:
		return HOST_CAMERA2D
	if node is Camera3D:
		return HOST_CAMERA3D
	if node is Control:
		return HOST_CONTROL
	if node is Node2D:
		return HOST_NODE2D
	if node is Node3D:
		return HOST_NODE3D
	return HOST_UNKNOWN

static func get_host_context_for_dimension(selected_dimension: String) -> String:
	if selected_dimension == "2D":
		return HOST_NODE2D
	if selected_dimension == "3D":
		return HOST_NODE3D
	if selected_dimension == HOST_CONTROL:
		return HOST_CONTROL
	return HOST_UNKNOWN

static func get_allowed_host_contexts(brick_type: String) -> Array:
	return _get_native_metadata().get_allowed_host_contexts(brick_type)

static func is_compatible_with_host_context(brick_type: String, host_context: String) -> bool:
	return _get_native_metadata().is_compatible_with_host_context(brick_type, host_context)

static func get_host_context_note(brick_type: String) -> String:
	var allowed := get_allowed_host_contexts(brick_type)
	if allowed.size() == SUPPORTED_HOST_CONTEXTS.size():
		return ""
	return "Host: %s only." % "/".join(PackedStringArray(allowed))

# Stubs that do nothing yet: hidden from menus and skipped at runtime.
static func is_unavailable_brick(brick_type: String) -> bool:
	return bool(_info(brick_type).get("unavailable", false)) or brick_type.contains("(stub)")

static func is_experimental_brick(brick_type: String) -> bool:
	return bool(_info(brick_type).get("experimental", false))

# Control-only bricks that may still run on another host when their target_ui names a Control elsewhere.
static func is_remote_target_brick(brick_type: String) -> bool:
	return bool(_info(brick_type).get("remote_target", false))

static func get_incompatible_brick_summary(bricks: Dictionary, host_context: String) -> Array:
	var incompatible: Array = []
	for node_id in bricks:
		var b = bricks[node_id]
		if not b is Dictionary:
			continue
		if not b.get("enabled", true):
			continue
		var brick_type := str(b.get("brick_type", b.get("type", "")))
		var category := str(b.get("category", b.get("type", "")))
		if not is_compatible_with_host_context(brick_type, host_context):
			incompatible.append({
				"id": str(node_id),
				"brick_type": brick_type,
				"category": category,
				"host_context": host_context,
				"allowed_hosts": get_allowed_host_contexts(brick_type)
			})
	return incompatible


static func is_visible_for_dimension(brick_type: String, selected_dimension: String, host_context: String = "") -> bool:
	return _get_native_metadata().is_visible_for_dimension(brick_type, selected_dimension, host_context)

static func evaluate_visible_if(conditions: Dictionary, current_props: Dictionary) -> bool:
	return _get_native_metadata().evaluate_visible_if(conditions, current_props)

static func _build_menu_item(brick_type: String, selected_dimension: String, host_context: String = "",
		category: String = "") -> Variant:
	if brick_type == "---":
		return "---"
	if not is_visible_for_dimension(brick_type, selected_dimension, host_context):
		return null
	if is_unavailable_brick(brick_type):
		return null
	var classification := get_dimension_classification(brick_type)
	var context := host_context
	if context.strip_edges().is_empty():
		context = get_host_context_for_dimension(selected_dimension)
	var experimental := is_experimental_brick(brick_type)
	var display := brick_type
	# Label only; the brick type and saved data are unchanged.
	var info := _info(brick_type, category)
	if bool(info.get("host_labelled", false)):
		if context == HOST_NODE2D or context == HOST_CAMERA2D:
			display += " (2D)"
		elif context == HOST_NODE3D or context == HOST_CAMERA3D:
			display += " (3D)"
		elif context == HOST_CONTROL:
			display += " (UI)"
	if experimental:
		display += " (Experimental)"
	var icon_type := brick_type
	var menu_icons: Dictionary = info.get("menu_icons", {})
	if not menu_icons.is_empty():
		icon_type = menu_icons.get(selected_dimension, brick_type)
	var tooltip: String = info.get("menu_tooltip", "")
	if tooltip.is_empty():
		if classification == "2D":
			tooltip = "2D-only surface."
		elif classification == "3D":
			tooltip = "3D-only surface."
	var host_note := get_host_context_note(brick_type)
	if not host_note.is_empty():
		tooltip = host_note if tooltip.is_empty() else "%s %s" % [tooltip, host_note]
	if experimental:
		var note := "Experimental: still in development; it may change or be incomplete."
		tooltip = note if tooltip.is_empty() else "%s %s" % [tooltip, note]
	return {
		"type": brick_type,
		"display": display,
		"icon_type": icon_type,
		"tooltip": tooltip,
		"disabled": false,
		"experimental": experimental,
		"dimension": classification,
		"allowed_hosts": get_allowed_host_contexts(brick_type)
	}

static func filter_menu_items(items: Array, selected_dimension: String, host_context: String = "",
		category: String = "") -> Array:
	var result: Array = []
	var last_was_separator := true
	for item in items:
		if item is Dictionary:
			var existing_type := str(item.get("type", ""))
			if existing_type.is_empty() or not is_visible_for_dimension(existing_type, selected_dimension, host_context):
				continue
			result.append(item)
			last_was_separator = false
			continue
		var item_name := str(item)
		if item_name == "---":
			if not last_was_separator and not result.is_empty():
				result.append("---")
				last_was_separator = true
			continue
		var entry = _build_menu_item(item_name, selected_dimension, host_context, category)
		if entry == null:
			continue
		result.append(entry)
		last_was_separator = false
	if not result.is_empty():
		var last_item = result[-1]
		if last_item is String and last_item == "---":
			result.pop_back()
	return result

static func build_dimension_menu(categories: Dictionary, selected_dimension: String, host_context: String = "",
		category: String = "") -> Dictionary:
	var result := {}
	for cat_name in categories.keys():
		var filtered = filter_menu_items(categories[cat_name], selected_dimension, host_context, category)
		if not filtered.is_empty():
			result[cat_name] = filtered
	return result

