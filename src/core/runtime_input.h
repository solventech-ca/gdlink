/**
 * Runtime input capture and listener wiring, native.
 *
 * Static functions run on a runtime node (the native GDLinkRuntime node, which owns mouse_state / touch_state /
 * ui_state / signal_triggers / _connected_signals). Behaviours to know: the wheel counts both press and release events,
 * a press released before the tick clears its "just pressed" edge, and pinch_delta holds finger distances.
 *
 *   capture_input(rt, event)        mouse buttons / wheel / motion (+ position refresh), touch press / release (tap,
 *                                   swipe classification) and drag.
 *   refresh_mouse_position(rt, p)   viewport and canvas-corrected 2D world position (p = Vector2, or null to poll).
 *   setup_ui_listeners(rt)          UI Hover / UI Click targets: ui_state entries + signal connections to the runtime's
 *                                   _on_ui_* entry points: one connection per control / signal / runtime, bound
 *                                   to the control's instance id; _ui_listener_keys maps it to every listener key
 *                                   on that control.
 *   setup_signal_listeners(rt)      Signal listeners: connect target signals to the runtime's _on_signal_triggered,
 *                                   one connection per target / signal / runtime; _signal_listener_keys maps it
 *                                   to every listener id.
 *   on_ui_hover / on_ui_button_pressed / on_ui_gui_input / on_signal_triggered: the handlers behind those entry points.
 *   now_msec / set_clock_override_msec: the tap/swipe clock (tests can pin it; -1 = real time).
 *   latch_input(event)              feeds only the key / button tap latch (input_latch.h); capture_input does it too.
 */

#ifndef GDLINK_RUNTIME_INPUT_H
#define GDLINK_RUNTIME_INPUT_H

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/object.hpp>

namespace godot {

class GDLinkRuntimeInput : public Object {
    GDCLASS(GDLinkRuntimeInput, Object)

    static int64_t clock_override_msec;

protected:
    static void _bind_methods();

public:
    static void capture_input(Node *p_runtime, const Ref<InputEvent> &p_event);
    static void refresh_mouse_position(Node *p_runtime, const Variant &p_screen_position);
    static void setup_ui_listeners(Node *p_runtime);
    static void setup_signal_listeners(Node *p_runtime);

    static void on_ui_hover(Node *p_runtime, const Variant &p_target_id, bool p_entered);
    static void on_ui_button_pressed(Node *p_runtime, const Variant &p_target_id);
    static void on_ui_gui_input(Node *p_runtime, const Ref<InputEvent> &p_event, const Variant &p_target_id);
    static void on_signal_triggered(Node *p_runtime, const Variant &p_signal_key);

    static int64_t now_msec();
    static void set_clock_override_msec(int64_t p_msec) { clock_override_msec = p_msec; }
};

} // namespace godot

#endif // GDLINK_RUNTIME_INPUT_H
