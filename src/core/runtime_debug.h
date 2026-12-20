/**
 * The runtime's visual-debug event path, editor-debugger capture, FPS overlay and watched-variable
 * log, native.
 *
 * Static functions run on a runtime node (the native GDLinkRuntime node, which owns the variables they read and write
 * by name):
 *
 *   Visual debug (game -> editor graph pulses):
 *     set_enabled(rt, on)          runtime flag + the manager's event capture; off clears both buffers.
 *     drain_native(rt)             each tick: manager events -> append_events -> manager buffer cleared.
 *     append_events(rt, events)    drops the per-tick "listener evaluated" heartbeat, deep-copies each event, stamps
 *                                  runtime_path / owner_path when absent; ring of 1000, oldest dropped.
 *     consume_events / clear_events.
 *     forward(rt)                  each tick, only with the editor debugger attached and debug on: the focused runtime
 *                                  sends its events ("gdlink_debug:events"); an unfocused one clears its buffer.
 *     register_capture(rt)         _ready with the debugger attached: joins the runtime group; the first runtime
 * registers the one process-wide "gdlink_debug" capture (to the runtime's _on_debugger_message); every runtime says
 * "gdlink_debug:hello". release_capture(rt)          _exit_tree: the owning runtime unregisters the capture.
 *     on_debugger_message(rt, m, d) "enable" / "disable" / "focus" broadcast to the runtime group.
 *     apply_focus(rt, ids)         emit only if this runtime owns one of the viewed graph's brick ids (empty = all).
 *   FPS overlay: set_fps_display(rt, on), process(rt) (overlay text + position + XR panel, then the watch log),
 *     update_overlay_position(rt), update_process_state(rt), build_overlay_text(), describe_fps_limit().
 *   Watched variables: has_watched_variables(rt), log_watched_variables(rt) (at most once a second, only changed
 * values, through the runtime's _visual_debug_log bridge to the GDScript in-game console).
 *
 * Retained in GDScript (UI, not runtime): VisualDebug console (set_debug_mode, _visual_debug_log,
 * _sync_visual_debug_from_bricks), the editor-side GDLinkDebuggerPlugin.
 */

#ifndef GDLINK_RUNTIME_DEBUG_H
#define GDLINK_RUNTIME_DEBUG_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {

class GDLinkRuntimeDebug : public Object {
    GDCLASS(GDLinkRuntimeDebug, Object)

    static ObjectID debugger_hook;

protected:
    static void _bind_methods();

public:
    static void set_enabled(Node *p_runtime, bool p_enabled);
    static Array consume_events(Node *p_runtime);
    static void clear_events(Node *p_runtime);
    static void append_events(Node *p_runtime, const Array &p_events);
    static void drain_native(Node *p_runtime);
    static void forward(Node *p_runtime);
    static void register_capture(Node *p_runtime);
    static void release_capture(Node *p_runtime);
    static bool on_debugger_message(Node *p_runtime, const String &p_message, const Array &p_data);
    static void apply_focus(Node *p_runtime, const Array &p_focus_bricks);

    static void set_fps_display(Node *p_runtime, bool p_enabled);
    static void process(Node *p_runtime);
    static void update_overlay_position(Node *p_runtime);
    static void update_process_state(Node *p_runtime);
    static String build_overlay_text();
    static String describe_fps_limit();

    static bool has_watched_variables(Node *p_runtime);
    static void log_watched_variables(Node *p_runtime);

    // Tests only: an object with _dbg_is_active / _dbg_has_capture / _dbg_register_capture / _dbg_unregister_capture /
    // _dbg_send stands in for EngineDebugger (null restores it).
    static void set_debugger_hook(Object *p_hook);
};

}  // namespace godot

#endif  // GDLINK_RUNTIME_DEBUG_H
