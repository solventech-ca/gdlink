/**
 * NandGate
 *
 * Logic NAND gate - NOT(AND) - Returns true unless ALL inputs are true.
 */

#ifndef NAND_GATE_H
#define NAND_GATE_H

#include "../core/logic_brick.h"

namespace godot {

class NandGate : public LogicBrick {
    GDCLASS(NandGate, LogicBrick)

protected:
    static void _bind_methods();

public:
    NandGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // NAND_GATE_H
