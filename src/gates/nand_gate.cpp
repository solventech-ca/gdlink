/**
 * NandGate
 */

#include "nand_gate.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(NandGate) {
    s.id("nand").name("NAND").category(LogicBrick::TYPE_GATE).menu("Boolean").menu_slot(104).icon("LinkButton");
    s.menu_tooltip("Passes when at least one connected input is inactive.");
    s.prop_option("gate_type", "NAND", { "AND", "OR", "XOR", "NAND", "NOR" })
            .label("Type")
            .tooltip(
                    "Change the rule without reconnecting inputs. AND needs all, OR needs any, XOR needs exactly one, NAND needs at least one inactive, and NOR needs none active.");
}

void NandGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &NandGate::evaluate); }

NandGate::NandGate() { set_brick_type(TYPE_GATE); }

bool NandGate::evaluate(const Array &input_states) {
    if (input_states.is_empty()) {
        return true; // NAND with no inputs is true
    }

    // NAND: NOT(AND) - true unless ALL inputs are true
    for (int i = 0; i < input_states.size(); i++) {
        if (!input_states[i].operator bool()) {
            return true; // At least one false = NAND is true
        }
    }
    return false; // All true = NAND is false
}

void NandGate::_on_tick() {
    // Gate evaluation happens through connections
}
