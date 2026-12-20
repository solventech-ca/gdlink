# RuntimeTypes.gd - Typed data containers for GDLink runtime state
#
# These inner classes replace untyped Dictionary objects for fixed-shape internal
# structures. They provide compile-time type checking, IDE autocompletion, and
# map 1:1 to C++ nested structs (matching logic_brick.h patterns).
#
# IMPORTANT: Godot metadata serialization only accepts Dictionary/Array.
# These typed classes are for RUNTIME-INTERNAL state only.
#
# ══════════════════════════════════════════════════════════════════════════════
# C++ Variant Type Mapping Reference
# ══════════════════════════════════════════════════════════════════════════════
# GDScript       | C++ Godot        | Variant Enum
# ───────────────|──────────────────|──────────────────
# int            | int64_t          | Variant::INT
# float          | double           | Variant::FLOAT
# bool           | bool             | Variant::BOOL
# String         | String           | Variant::STRING
# Vector2        | Vector2          | Variant::VECTOR2
# Vector3        | Vector3          | Variant::VECTOR3
# Color          | Color            | Variant::COLOR
# NodePath       | NodePath         | Variant::NODE_PATH
# Dictionary     | Dictionary       | Variant::DICTIONARY
# Array          | Array            | Variant::ARRAY
#
# ══════════════════════════════════════════════════════════════════════════════
# Struct-Level C++ Mapping
# ══════════════════════════════════════════════════════════════════════════════
#
# GDScript class            | C++ target (logic_brick.h)
# ──────────────────────────|────────────────────────────────
# RuntimeTypes.ListenerState | LogicBrickRuntime::ListenerState (nested struct)
# RuntimeTypes.MotionState   | LogicBrickRuntime::MotionState  (nested struct)
#
# These are NOT registered Godot classes. They are plain data structs owned
# by the runtime, stored in HashMap<StringName, ListenerState> and direct
# member fields (_motion_state_2d, _motion_state_3d).
#
# ══════════════════════════════════════════════════════════════════════════════
# Serialization Boundary
# ══════════════════════════════════════════════════════════════════════════════
#
# RULE: Typed state objects NEVER cross the serialization boundary.
#
# - Brick data (properties, connections)    → Dictionary (from JSON/editor)
# - Listener internal state                 → ListenerState (runtime only)
# - Motion internal state                   → MotionState   (runtime only)
# - Gate context for GDScript callbacks     → Dictionary (serialized copy)
#   Native gate evaluation owns this path; user GDScript gate scripts receive
#   plain Dictionary context rather than typed runtime state objects.
#
# When saving/loading scenes, these objects are recreated from defaults.
# No persistence is needed — they represent per-frame transient state.
#
# ══════════════════════════════════════════════════════════════════════════════
# C++ Migration Checklist
# ══════════════════════════════════════════════════════════════════════════════
#
# 1. Create nested structs in logic_brick_runtime.h
# 2. Replace Dictionary<StringName, Variant> listener_states with
#    HashMap<StringName, ListenerState> listener_states
# 3. Replace _motion_state_2d / _motion_state_3d member Dicts with
#    MotionState _motion_state_2d, _motion_state_3d direct structs
# 4. Update all evaluate_* / execute_motion_* signatures to accept
#    ListenerState& / MotionState& instead of Dictionary
# 5. simple_move_accumulator / character_move_accumulator in MotionState
#    remain Dictionary — they hold dynamic per-node keyed data
# 6. Run --ci to verify zero regressions
#
# ══════════════════════════════════════════════════════════════════════════════

class_name RuntimeTypes
extends RefCounted

# ══════════════════════════════════════════════════════════════════════════════
# High-Performance Logic Enums (C++ Parity)
# ══════════════════════════════════════════════════════════════════════════════

enum BrickCategory {
	UNKNOWN = 0,
	LISTENER = 1,
	GATE = 2,
	EXECUTOR = 3
}

enum ListenerType {
	UNKNOWN = 0,
	ALWAYS = 1,
	DELAY = 2,
	KEYBOARD = 3,
	MOUSE = 4,
	TRANSFORM = 5,
	VARIABLE = 6,
	COLLISION = 7,
	RAY = 8,
	RANDOM = 9,
	MESSAGE = 10,
	EXECUTOR = 11,
	NEAR = 12,
	GAMEPAD = 13,
	TOUCH = 14,
	RADAR = 15,
	MOVEMENT = 16,
	UI_HOVER = 17,
	UI_CLICK = 18,
	SIGNAL = 19,
	GRAVITY = 20
}

enum PhysicsMode {
	SIMPLE = 0,
	FORCE = 1,
	VELOCITY = 2,
	CHARACTER = 3
}

enum MotionType {
	MOVE = 0,
	ROTATE = 1,
	TOP_DOWN = 2
}

enum ExecutorType {
	UNKNOWN = 0,
	MOTION = 1,
	MOTION_3D = 2,
	MOTION_2D = 3,
	TRANSFORM_2D = 4,
	TRANSFORM_3D = 5,
	VISIBILITY = 6,
	SCENE = 7,
	SOUND = 8,
	ANIMATION = 9,
	VARIABLE = 10,
	MATH = 11,
	MATERIAL = 12,
	MESSAGE = 13,
	PRINT = 14,
	MOUSE = 15,
	SPRITE = 16,
	CAMERA = 17,
	PARENT = 18,
	STATE = 19,
	CONSTRAINT = 20,
	EDIT_OBJECT = 21,
	RANDOM = 22,
	ARMATURE = 23,
	SERVO = 24,
	TRACK_TO = 25,
	FILTER_2D = 26,
	VIBRATION = 27,
	SHAPE_ACTION = 28,
	GROUP = 29,
	GAME = 30,
	LABEL = 31,
	PATH = 32,
	UI_CREATE = 33,
	UI_SET_PROPERTY = 34,
	UI_VISIBILITY = 35,
	UI_ANIMATE = 36,
	UI_REMOVE = 37,
	WINDOW = 38,
	SIGNAL = 39,
	GRAVITY = 40,
	PHYSICS_BONE = 41
}

# ══════════════════════════════════════════════════════════════════════════════

class ListenerState:
	## C++ target: struct ListenerState { int64_t pos_ticks; ... };
	var pos_ticks: int = 0            # C++: int64_t  — pulse frequency tick counter
	var neg_ticks: int = 0            # C++: int64_t  — negative edge tick counter
	var state: bool = false           # C++: bool     — current evaluation result
	var prev_state: bool = false      # C++: bool     — previous frame result (edge detection)
	var first_eval: bool = true       # C++: bool     — first-frame flag (always triggers once)
	var delay_ticks: int = 0          # C++: int64_t  — delay listener tick accumulator
	var is_on: bool = false           # C++: bool     — delay listener ON period flag
	var was_pressed: bool = false     # C++: bool     — keyboard/gamepad previous press state
	var is_continuous: bool = false   # C++: bool     — defines if listener evaluates continuously
	var needs_false_pulses: bool = false # C++: bool  — negative-logic gate connection requirements
	var meta: Dictionary = {}            # C++: Dictionary — per-listener dynamic metadata (Transform proxy, etc.)

# MotionState is native since GDLink 2.0 step 5b: GDLinkMotionState (src/core/runtime_tick.h), same fields.

