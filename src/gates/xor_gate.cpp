/**
 * XorGate
 */

#include "xor_gate.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(XorGate) {
    s.id("xor").name("XOR").category(LogicBrick::TYPE_GATE).menu("Boolean").menu_slot(103).icon("LinkButton");
    s.menu_tooltip("Passes when exactly one connected input is active.");
    s.prop_option("gate_type", "XOR", { "AND", "OR", "XOR", "NAND", "NOR" })
            .label("Type")
            .tooltip(
                    "Change the rule without reconnecting inputs. AND needs all, OR needs any, XOR needs exactly one, NAND needs at least one inactive, and NOR needs none active.");
}

void XorGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &XorGate::evaluate); }

XorGate::XorGate() { set_brick_type(TYPE_GATE); }

bool XorGate::evaluate(const Array &input_states) {
    if (input_states.is_empty()) { return false; }

    // XOR: Exactly ONE input must be true
    int true_count = 0;
    for (int i = 0; i < input_states.size(); i++) {
        if (input_states[i].operator bool()) { true_count++; }
    }
    return true_count == 1;
}

void XorGate::_on_tick() {
    // Gate evaluation happens through connections
}
