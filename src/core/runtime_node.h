/**
 * GDLinkRuntime, the native runtime node.
 *
 * The node owns every runtime variable as a property (not stored in scenes), and the lifecycle: ready (load graph ->
 * manager -> initial state -> motion states -> listeners -> visual debug -> start -> mouse-over hookup), start / stop
 * for games (shared GDLinkScheduler) and for the editor Test run (local physics timer), exit cleanup. The per-tick
 * body, input, look and visual debug stay in their focused components (GDLinkRuntimeTick / Input / Look / Debug), which
 * read and write the state by name, as do the native bricks. Every method other code calls by name keeps its name.
 *
 * Retained GDScript boundary: runtime/visual_debug.gd (in-game console, bubbles, draw helpers) is reached only from
 * set_debug_mode, _visual_debug_log and the verbose sync. Audio preload / warm-up (web only) is native.
 * _reset_listeners_for_new_states is the manager's no-op entry point.
 */

#ifndef GDLINK_RUNTIME_NODE_H
#define GDLINK_RUNTIME_NODE_H

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "runtime_debug.h"
#include "runtime_input.h"
#include "runtime_look.h"
#include "runtime_tick.h"

namespace godot {

class GDLinkRuntime : public Node {
    GDCLASS(GDLinkRuntime, Node)

public:
    // name, type, default, Variant type: every runtime variable (non-object ones).
#define GDLINK_RUNTIME_FIELDS(X) \
    X(Dictionary, brick_data, Dictionary(), DICTIONARY) \
    X(Array, connections, Array(), ARRAY) \
    X(bool, is_running, false, BOOL) \
    X(double, _tick_delta, 1.0 / 60.0, FLOAT) \
    X(Dictionary, cpp_bricks_map, Dictionary(), DICTIONARY) \
    X(Array, incompatible_brick_diagnostics, Array(), ARRAY) \
    X(double, logic_tick_rate, 60.0, FLOAT) \
    X(bool, debug_mode, false, BOOL) \
    X(bool, visual_debug_enabled, false, BOOL) \
    X(Array, _visual_debug_events, Array(), ARRAY) \
    X(bool, _visual_debug_should_emit, true, BOOL) \
    X(bool, _visual_debug_debugger_capture_registered, false, BOOL) \
    X(int64_t, _visual_debug_forward_count, 0, INT) \
    X(int64_t, _watched_variable_last_log_msec, 0, INT) \
    X(Dictionary, _watched_variable_signatures, Dictionary(), DICTIONARY) \
    X(Dictionary, mouse_state, Dictionary(), DICTIONARY) \
    X(Dictionary, touch_state, Dictionary(), DICTIONARY) \
    X(Array, received_messages, Array(), ARRAY) \
    X(Array, _incoming_messages, Array(), ARRAY) \
    X(Dictionary, ui_state, Dictionary(), DICTIONARY) \
    X(Dictionary, _ui_listener_keys, Dictionary(), DICTIONARY) \
    X(int64_t, state_mask, 1, INT) \
    X(int64_t, _pending_state_mask, 1, INT) \
    X(int64_t, _runtime_node_state_mask, 1, INT) \
    X(bool, mouse_over_target, false, BOOL) \
    X(Dictionary, active_joints, Dictionary(), DICTIONARY) \
    X(Dictionary, wander_angles, Dictionary(), DICTIONARY) \
    X(Dictionary, signal_triggers, Dictionary(), DICTIONARY) \
    X(Dictionary, _signal_listener_keys, Dictionary(), DICTIONARY) \
    X(Array, _connected_signals, Array(), ARRAY) \
    X(bool, _fps_viewport_connection_active, false, BOOL)

// NOLINTBEGIN(bugprone-macro-parentheses): T is a type name
#define GDLINK_RUNTIME_DECLARE_FIELD(T, N, D, V) \
private: \
    T N = D; \
\
public: \
    T _rt_get_##N() const { return N; } \
    void _rt_set_##N(const T &p_value) { N = p_value; }
// NOLINTEND(bugprone-macro-parentheses)

    GDLINK_RUNTIME_FIELDS(GDLINK_RUNTIME_DECLARE_FIELD)

private:
    // Object-valued variables (Variant so a freed object reads as null, as in GDScript).
    Variant runtime_timer;
    Variant cpp_manager;
    Variant _fps_canvas;
    Variant _fps_label;
    Variant _xr_fps_label;
    Ref<GDLinkMotionState> _motion_state_2d;
    Ref<GDLinkMotionState> _motion_state_3d;

    // The FPS / Mouse Look executors of brick_data in graph order, read every tick by
    // GDLinkRuntimeLook::pre_init_for_state. Rebuilt when brick_data is another Dictionary or another size, and on
    // every load_brick_data.
    Array look_executors;
    Dictionary look_executors_source;
    int64_t look_executors_source_size = -1;

    // Audio preload / warm-up: process-wide (heap: nothing destroyed after unload).
    struct AudioStatics {
        Dictionary preload_cache;
        Dictionary playback_warm_cache;
        Dictionary player_warm_cache;
        bool player_warm_started = false;
        bool preload_started = false;
        PackedStringArray preload_queue;
    };
    static AudioStatics *audio;
    static AudioStatics &audio_statics();

    static Ref<Resource> visual_debug_script();
    static void visual_debug_set_visible(bool p_visible);

    Node *object_or_null(const Variant &p_value) const;

    // Audio helpers.
    void start_audio_preload_queue();
    void collect_scene_file_audio_paths(
            const String &p_scene_path, PackedStringArray &r_paths, Dictionary &r_seen, Dictionary &r_visited) const;
    Dictionary collect_current_scene_global_references() const;
    PackedStringArray collect_audio_preload_paths(
            const Dictionary &p_global_vars, const Dictionary &p_referenced) const;
    void start_audio_player_warmup_from_input(const Ref<InputEvent> &p_event);
    void warm_audio_stream_playback(const String &p_path, const Ref<Resource> &p_stream);

protected:
    static void _bind_methods();

public:
    GDLinkRuntime();

    static bool is_audio_resource_path(const String &p_path);
    static void release_statics();
    static String host_context_for_node(Node *p_node);

    void _ready() override;
    void _exit_tree() override;
    void _input(const Ref<InputEvent> &p_event) override;
    void _process(double p_delta) override;

    Variant get_runtime_timer() const;
    void set_runtime_timer(const Variant &p_value) { runtime_timer = p_value; }
    Variant get_cpp_manager() const;
    void set_cpp_manager(const Variant &p_value) { cpp_manager = p_value; }
    Variant get__fps_canvas() const { return _fps_canvas; }
    void set__fps_canvas(const Variant &p_value) { _fps_canvas = p_value; }
    Variant get__fps_label() const { return _fps_label; }
    void set__fps_label(const Variant &p_value) { _fps_label = p_value; }
    Variant get__xr_fps_label() const { return _xr_fps_label; }
    void set__xr_fps_label(const Variant &p_value) { _xr_fps_label = p_value; }
    Ref<GDLinkMotionState> get__motion_state_2d() const { return _motion_state_2d; }
    void set__motion_state_2d(const Ref<GDLinkMotionState> &p_value) { _motion_state_2d = p_value; }
    Ref<GDLinkMotionState> get__motion_state_3d() const { return _motion_state_3d; }
    void set__motion_state_3d(const Ref<GDLinkMotionState> &p_value) { _motion_state_3d = p_value; }

    Array get_look_executors();

    // Graph and lifecycle.
    void load_brick_data();
    Variant records_from_saved_graph(const Dictionary &p_saved, const String &p_owner_name);
    void start_runtime();
    void start_runtime_editor();
    void stop_runtime();
    void stop_runtime_editor();
    void start_ticking();
    void ensure_runtime_timer();
    void scheduled_tick(double p_delta);
    void execute_bricks();
    void setup_cpp_runtime();
    void initialize_motion_states();
    void initialize_listener_states();
    void reset_listeners_for_new_states(int64_t p_old_mask, int64_t p_new_mask);
    void setup_mouse_over();
    void setup_csg_mouse_proxy(Node *p_csg);

    // Debug.
    void set_debug_mode(bool p_enabled);
    void visual_debug_log(const String &p_context, const String &p_message);
    void sync_visual_debug_from_bricks();

    // Audio entry points (deferred calls).
    void process_audio_preload_queue_step();
    void warm_preloaded_audio_players_step(int64_t p_index);
    void warm_audio_stream_player(const String &p_path, const Ref<Resource> &p_stream);
    void finish_audio_warmup_player(Node *p_player, const String &p_path);

    // Entry points kept by name; each forwards to its focused component.
    void ui_hover_entered(const Variant &p_target_id) { GDLinkRuntimeInput::on_ui_hover(this, p_target_id, true); }
    void ui_hover_exited(const Variant &p_target_id) { GDLinkRuntimeInput::on_ui_hover(this, p_target_id, false); }
    void ui_button_pressed(const Variant &p_target_id) { GDLinkRuntimeInput::on_ui_button_pressed(this, p_target_id); }
    void ui_gui_input(const Ref<InputEvent> &p_event, const Variant &p_target_id) {
        GDLinkRuntimeInput::on_ui_gui_input(this, p_event, p_target_id);
    }
    void signal_triggered(const Variant &p_signal_key) { GDLinkRuntimeInput::on_signal_triggered(this, p_signal_key); }
    void setup_ui_listeners() { GDLinkRuntimeInput::setup_ui_listeners(this); }
    void setup_signal_listeners() { GDLinkRuntimeInput::setup_signal_listeners(this); }
    void refresh_mouse_position(const Variant &p_screen_position) {
        GDLinkRuntimeInput::refresh_mouse_position(this, p_screen_position);
    }
    void mouse_entered_target() { mouse_over_target = true; }
    void mouse_exited_target() { mouse_over_target = false; }
    void set_visual_debug_enabled(bool p_enabled) { GDLinkRuntimeDebug::set_enabled(this, p_enabled); }
    Array consume_visual_debug_events() { return GDLinkRuntimeDebug::consume_events(this); }
    void clear_visual_debug_events() { GDLinkRuntimeDebug::clear_events(this); }
    void append_visual_debug_events(const Array &p_events) { GDLinkRuntimeDebug::append_events(this, p_events); }
    void drain_native_visual_debug_events() { GDLinkRuntimeDebug::drain_native(this); }
    void register_visual_debug_debugger_capture() { GDLinkRuntimeDebug::register_capture(this); }
    bool on_debugger_message(const String &p_message, const Array &p_data) {
        return GDLinkRuntimeDebug::on_debugger_message(this, p_message, p_data);
    }
    void apply_visual_debug_focus(const Array &p_focus) { GDLinkRuntimeDebug::apply_focus(this, p_focus); }
    void forward_visual_debug_events() { GDLinkRuntimeDebug::forward(this); }
    void set_fps_display(bool p_enabled) { GDLinkRuntimeDebug::set_fps_display(this, p_enabled); }
    void update_runtime_process_state() { GDLinkRuntimeDebug::update_process_state(this); }
    bool has_watched_variables() { return GDLinkRuntimeDebug::has_watched_variables(this); }
    void update_fps_overlay_position() { GDLinkRuntimeDebug::update_overlay_position(this); }
    void apply_character_physics() { GDLinkRuntimeTick::apply_character_physics(this); }
    void apply_accumulated_simple_moves() { GDLinkRuntimeTick::apply_simple_moves(this); }
    void check_fps_look_mouse_release() { GDLinkRuntimeLook::check_release(this); }
    void pre_init_fps_look_for_state(int64_t p_mask) { GDLinkRuntimeLook::pre_init_for_state(this, p_mask); }
    void deactivate_fps_look_mode() { GDLinkRuntimeLook::deactivate(this); }
    void store_received_message(const String &p_subject, const String &p_body, Node *p_sender) {
        GDLinkRuntimeTick::store_message(this, p_subject, p_body, p_sender);
    }
    Array get_received_messages_copy() const { return received_messages.duplicate(true); }
};

} // namespace godot

#endif // GDLINK_RUNTIME_NODE_H
