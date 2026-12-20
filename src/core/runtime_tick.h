/**
 * The per-tick body of a GDLink runtime, native.
 *
 * GDLinkMotionState  - per-runtime motion state, read and written by name by the Motion/Servo executors and the
 * post-tick resolvers. GDLinkRuntimeTick  - static functions run on a runtime node (the native GDLinkRuntime node,
 * which owns its state variables): execute(rt): one logic tick, in this order: mouse position refresh -> jump cooldowns
 * -> local Timer variables -> inbox swap (received_messages = messages delivered since the last tick) ->
 * LogicBrickManager.execute_full_tick (listeners, gates, executors, state commit) -> visual-debug drain/forward
 * (GDLinkRuntimeDebug) -> committed state mask -> FPS-look pre-init (GDLinkRuntimeLook) -> Simple Move apply ->
 * Character apply -> FPS-look release (GDLinkRuntimeLook) -> transient mouse/touch/UI edge reset. A stopped runtime or
 * one with no bricks does nothing.
 */

#ifndef GDLINK_RUNTIME_TICK_H
#define GDLINK_RUNTIME_TICK_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace godot {

class GDLinkMotionState : public RefCounted {
    GDCLASS(GDLinkMotionState, RefCounted)

#define GDLINK_MOTION_FIELDS(X) \
    X(int64_t, jumps_remaining, 1, INT) \
    X(int64_t, max_jumps_capacity, 1, INT) \
    X(int64_t, jump_count, 0, INT) \
    X(bool, was_on_floor, false, BOOL) \
    X(bool, jump_triggered, false, BOOL) \
    X(double, jump_cooldown, 0.0, FLOAT) \
    X(int64_t, last_move_frame, -1, INT) \
    X(bool, horizontal_movement_this_frame, false, BOOL) \
    X(bool, physics_pending, false, BOOL) \
    X(Dictionary, simple_move_accumulator, Dictionary(), DICTIONARY) \
    X(Dictionary, character_move_accumulator, Dictionary(), DICTIONARY) \
    X(double, gravity, 980.0, FLOAT) \
    X(Vector2, floor_velocity_2d, Vector2(), VECTOR2) \
    X(Vector3, floor_velocity_3d, Vector3(), VECTOR3) \
    X(bool, surface_relative, false, BOOL) \
    X(bool, align_to_surface, true, BOOL) \
    X(double, align_time, 0.15, FLOAT)

// NOLINTBEGIN(bugprone-macro-parentheses): T is a type name
#define GDLINK_DECLARE_FIELD(T, N, D, V) \
private: \
    T N = D; \
\
public: \
    T get_##N() const { return N; } \
    void set_##N(const T &p_value) { N = p_value; }
// NOLINTEND(bugprone-macro-parentheses)

    GDLINK_MOTION_FIELDS(GDLINK_DECLARE_FIELD)

protected:
    static void _bind_methods();

public:
    // Back to the state a runtime starts with (stop_runtime); gravity and surface settings are kept.
    void reset_jump_state();
};

// Names and dictionary keys used on every runtime every tick, made once instead of on each use (a StringName or String
// built from a C string costs a hash and an allocation). Heap: freed by release_statics before the engine unloads.
struct GDLinkTickKeys {
    // Runtime variables, by name (runtimes that are not a GDLinkRuntime: the frozen GDScript parity runtimes).
    StringName is_running = "is_running", brick_data = "brick_data", tick_delta = "_tick_delta";
    StringName motion_state_2d = "_motion_state_2d", motion_state_3d = "_motion_state_3d";
    StringName incoming_messages = "_incoming_messages", received_messages = "received_messages";
    StringName cpp_manager = "cpp_manager", state_mask = "state_mask", pending_state_mask = "_pending_state_mask";
    StringName debug_mode = "debug_mode", mouse_state = "mouse_state", touch_state = "touch_state",
               ui_state = "ui_state";
    StringName visual_debug_enabled = "visual_debug_enabled";
    StringName execute_full_tick = "execute_full_tick", get_global_state = "get_global_state";
    StringName scheduled_tick = "_scheduled_tick";
    // Message delivery (MessageExecutor): the hook method, the runtime's inbox method, the runtime's node name / path.
    StringName on_message = "on_message", store_received_message = "_store_received_message";
    StringName runtime_name = "GDLinkRuntime";
    NodePath runtime_path = NodePath("GDLinkRuntime");
    // Global variables (the GDLinkGlobals autoload), read by name by Variable listeners every tick.
    NodePath globals_path = NodePath("/root/GDLinkGlobals");
    StringName has_variable = "has_variable", get_variable = "get_variable";
    // Sprite executor (fired every tick by facing / animation chains): property keys and node property names.
    Variant sp_action = "action", sp_mode = "mode", sp_loop = "loop", sp_target_node = "target_node",
            sp_verbose = "verbose";
    Variant sp_modulate = "modulate", sp_apply_flip_h = "apply_flip_h", sp_flip_h = "flip_h",
            sp_apply_flip_v = "apply_flip_v";
    Variant sp_flip_v = "flip_v", sp_animation = "animation", sp_speed_scale = "speed_scale";
    StringName modulate_name = "modulate", flip_h_name = "flip_h", flip_v_name = "flip_v";
    // Host metadata.
    StringName local_variables = "local_variables", local_var_types = "local_var_types",
               logic_state_mask = "_logic_state_mask";
    // Dictionary keys.
    Variant mouse_position = "mouse_position", mouse_position_world_2d = "mouse_position_world_2d";
    Variant mouse_delta = "mouse_delta", wheel_delta = "wheel_delta", buttons_pressed = "buttons_pressed";
    Variant buttons_just_pressed = "buttons_just_pressed", buttons_pressed_last_frame = "buttons_pressed_last_frame";
    Variant just_pressed = "just_pressed", just_released = "just_released", just_tapped = "just_tapped";
    Variant just_swiped = "just_swiped", pinch_delta = "pinch_delta";
    Variant enter_triggered = "enter_triggered", exit_triggered = "exit_triggered", click_triggered = "click_triggered";
    Variant fps_look_active = "fps_look_active", properties = "properties", state_mask_key = "state_mask";
    Variant timer_type = "Timer", running = "running", paused = "paused", elapsed_seconds = "elapsed_seconds";
    Variant mode = "mode", duration_seconds = "duration_seconds";
};

class GDLinkRuntimeTick : public Object {
    GDCLASS(GDLinkRuntimeTick, Object)

    static GDLinkTickKeys *tick_keys;

protected:
    static void _bind_methods();

public:
    static const GDLinkTickKeys &keys();
    static void release_statics();

    static void execute(Node *p_runtime);
    static void store_message(Node *p_runtime, const String &p_subject, const String &p_body, Node *p_sender);
    static void update_local_timers(Node *p_runtime, double p_delta);
    static void reset_transient_input(Node *p_runtime);
    static void reset_runtime_state(Node *p_runtime);
    static void apply_simple_moves(Node *p_runtime);
    static void apply_character_physics(Node *p_runtime);
};

}  // namespace godot

#endif  // GDLINK_RUNTIME_TICK_H
