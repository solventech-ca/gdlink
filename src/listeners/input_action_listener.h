/**
 * InputActionListener
 *
 * Reacts to an InputMap action (Project Settings > Input Map), the Godot way to read input: players can rebind it,
 * and one action can take keys, mouse buttons and gamepad buttons or sticks together.
 * - Trigger: While Held, On Press, On Release (taps shorter than a tick are not lost, see core/input_latch.h)
 * - Exact Match: ignore the press when extra modifier keys are held
 * - Invert
 * - Expose Data: the action's strength (0..1) and pressed state into variables
 */

#ifndef INPUT_ACTION_LISTENER_H
#define INPUT_ACTION_LISTENER_H

#include "../core/logic_brick.h"
#include "../core/input_latch.h"

namespace godot {

class InputActionListener : public LogicBrick {
    GDCLASS(InputActionListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    bool was_pressed = false;
    bool verbose_hold_active = false;
    String _warned_action;  // the missing action already reported once
    GDLinkLatchCursor _latch;
    Node *_cached_runtime_node = nullptr;
    Node *_cached_game_object = nullptr;

public:
    InputActionListener();

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // INPUT_ACTION_LISTENER_H
