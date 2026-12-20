/**
 * MouseListener
 *
 * Detects all mouse input natively:
 * - Button detection (Left, Right, Middle, Button4, Button5)
 * - Movement X/Y/XY (delta threshold from runtime mouse_state)
 * - Wheel Up/Down/Delta
 * - Mouse Over / Mouse Over Any (physics raycast + visual node hit testing)
 * - Trigger modes: While Held, On Press, On Release
 * - Invert option
 */

#ifndef MOUSE_LISTENER_H
#define MOUSE_LISTENER_H

#include "../core/logic_brick.h"
#include "../core/input_latch.h"

namespace godot {

class MouseListener : public LogicBrick {
    GDCLASS(MouseListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    // State tracking for each button
    bool was_left_pressed;
    bool was_right_pressed;
    bool was_middle_pressed;
    bool was_xbutton1_pressed;
    bool was_xbutton2_pressed;

    // Cached nodes
    Node *_cached_runtime_node;
    Node *_cached_game_object;

    // Returns true if the event name requires complex evaluation (not simple button)
    static bool is_complex_mouse_event(const String &event_name);

    // Cached derived state
    bool _is_complex_event;
    bool _verbose_hold_active = false;
    GDLinkLatchCursor _latch;  // button presses / releases between ticks

    // Helper to get previous state for a button
    bool get_was_pressed(int button_index) const;
    void set_was_pressed(int button_index, bool value);

    // Complex event helpers
    bool evaluate_movement(const Dictionary &props, const Dictionary &mouse_state);
    bool evaluate_wheel(const Dictionary &props, const Dictionary &mouse_state);
    bool evaluate_mouse_over(bool any_object, bool mouse_over_flag);

public:
    MouseListener();
    ~MouseListener() override;

    // Core evaluation
    bool evaluate();
    void reset_state();

    // Overrides from LogicBrick
    void _on_tick() override;
    void _on_property_changed(const String &p_name, const Variant &p_old_value, const Variant &p_new_value) override;
};

} // namespace godot

#endif // MOUSE_LISTENER_H
