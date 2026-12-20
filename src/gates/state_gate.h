/**
 * StateGate
 *
 * State filter gate - Returns true when the global state mask intersects
 * with this brick's configured state_mask property.
 * Unlike other gates, it does NOT aggregate inputs; it checks runtime state.
 *
 *   return (rt.state_mask & required_mask) != 0
 */

#ifndef STATE_GATE_H
#define STATE_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class StateGate : public LogicBrick {
    GDCLASS(StateGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    StateGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // STATE_GATE_H
