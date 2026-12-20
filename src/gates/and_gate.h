/**
 * AndGate
 *
 * Logic AND gate - Returns true only when ALL inputs are true.
 */

#ifndef AND_GATE_H
#define AND_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class AndGate : public LogicBrick {
    GDCLASS(AndGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    AndGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // AND_GATE_H
