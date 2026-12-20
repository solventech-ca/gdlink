/**
 * XorGate
 *
 * Logic XOR gate - Exactly ONE input must be true.
 */

#ifndef XOR_GATE_H
#define XOR_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class XorGate : public LogicBrick {
    GDCLASS(XorGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    XorGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // XOR_GATE_H
