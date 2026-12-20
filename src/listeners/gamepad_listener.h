/**
 * GamepadListener
 *
 * Evaluates gamepad input: buttons, axes, triggers, D-pad.
 * Supports Press/Release/Hold edge detection with per-instance state.
 */

#ifndef GAMEPAD_LISTENER_H
#define GAMEPAD_LISTENER_H

#include "../core/logic_brick.h"
#include <godot_cpp/templates/hash_map.hpp>

namespace godot {

class GamepadListener : public LogicBrick {
    GDCLASS(GamepadListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    // Per-input state tracking for Press/Release edge detection.
    HashMap<String, bool> input_states;
    bool verbose_hold_active = false;
    Node *_cached_runtime_node = nullptr;
    Node *_cached_game_object = nullptr;

    // Constant mapping helpers
    static JoyButton get_button_constant(const String &name);
    static JoyAxis get_axis_constant(const String &name);
    static JoyButton get_dpad_constant(const String &name);
    static JoyAxis get_trigger_constant(const String &name);

public:
    GamepadListener();

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // GAMEPAD_LISTENER_H
