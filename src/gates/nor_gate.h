/**
 * NorGate
 *
 * Logic NOR gate - NOT(OR) - Returns true only when ALL inputs are false.
 */

#ifndef NOR_GATE_H
#define NOR_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class NorGate : public LogicBrick {
    GDCLASS(NorGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    NorGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // NOR_GATE_H
