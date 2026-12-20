@tool
extends RefCounted

# DPI scaling: spacing constants
var editor_scale: float = 1.0  # Detected scale factor (1.0 = 96 DPI, 2.0 = 4K/192 DPI)
const BASE_COLUMN_GAP = 150  # Base horizontal spacing at 1x scale
const BASE_BRICK_VERTICAL_GAP = 25  # Base vertical spacing at 1x scale

# Runtime values (normalized by DPI scale)
var column_gap: float = 150.0  # Will be normalized in detect_dpi_scale()
var brick_vertical_gap: float = 25.0  # Will be normalized in detect_dpi_scale()

# Brick widths (DPI-normalised)
const BASE_BRICK_WIDTH_VALUE = 520.0  # Uniform width for all brick types at 1x scale
var brick_width: Dictionary = {
	"Listener": 520.0,  # Will be normalized in detect_dpi_scale()
	"Gate": 520.0,      # Will be normalized in detect_dpi_scale()
	"Executor": 520.0   # Will be normalized in detect_dpi_scale()
}

# --- Colors ---
const COLOR_SENSOR = Color("#e05353")      # Red
const COLOR_CONTROLLER = Color("#53e053")  # Green
const COLOR_EXECUTOR = Color("#5353e0")    # Blue

## Detect editor DPI scale factor and normalize spacing constants
func detect_dpi_scale(editor_plugin) -> void:
	var detected_scale = 1.0

	# Check if user has enabled manual override in Project Settings
	if (ProjectSettings.has_setting("gdlink/dpi_scale_override_enabled")
			and ProjectSettings.get_setting("gdlink/dpi_scale_override_enabled")):
		var manual_scale = ProjectSettings.get_setting("gdlink/dpi_scale_value", 1.0)
		detected_scale = manual_scale
	else:
		# Try EditorInterface for auto-detection (most reliable)
		if editor_plugin:
			var editor_interface = editor_plugin.get_editor_interface()
			if editor_interface and editor_interface.has_method("get_editor_scale"):
				detected_scale = editor_interface.get_editor_scale()
	# Store detected scale (clamped to safe range)
	editor_scale = clamp(detected_scale, 0.5, 4.0)

	# Keep the existing DPI compensation for gaps. Width follows the actual GraphNode.
	var scale_factor = pow(editor_scale, 1.5)

	column_gap = BASE_COLUMN_GAP / scale_factor
	brick_vertical_gap = BASE_BRICK_VERTICAL_GAP / scale_factor

	for category in brick_width:
		brick_width[category] = width_for(category, editor_scale)

static func width_for(category: String, scale_factor: float) -> float:
	var base := BASE_BRICK_WIDTH_VALUE if category in ["Listener", "Gate", "Executor"] else 360.0
	return base * scale_factor

func metrics() -> Dictionary:
	return {"brick_width": brick_width, "column_gap": column_gap,
		"brick_vertical_gap": brick_vertical_gap, "editor_scale": editor_scale}
