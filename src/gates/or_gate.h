/**
 * OrGate
 *
 * Logic OR gate - Returns true when ANY input is true.
 */

#ifndef OR_GATE_H
#define OR_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class OrGate : public LogicBrick {
    GDCLASS(OrGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    OrGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // OR_GATE_H
