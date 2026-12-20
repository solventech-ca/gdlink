/**
 * AndGate
 */

#include "and_gate.h"
#include <godot_cpp/core/class_db.hpp>
#include "../core/brick_schema.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(AndGate) {
    s.id("and").name("AND").category(LogicBrick::TYPE_GATE).menu("Boolean").menu_slot(101).icon("LinkButton");
    s.menu_tooltip("Passes when every connected input is active.");
    s.prop_option("gate_type", "AND", { "AND", "OR", "XOR", "NAND", "NOR" })
            .label("Type")
            .tooltip(
                    "Change the rule without reconnecting inputs. AND needs all, OR needs any, XOR needs exactly one, NAND needs at least one inactive, and NOR needs none active.");
}

void AndGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &AndGate::evaluate); }

AndGate::AndGate() { set_brick_type(TYPE_GATE); }

bool AndGate::evaluate(const Array &input_states) {
    if (input_states.is_empty()) {
        return false; // AND with no inputs is false
    }

    // AND: ALL inputs must be true
    for (int i = 0; i < input_states.size(); i++) {
        if (!input_states[i].operator bool()) {
            return false; // Any false = AND is false
        }
    }
    return true; // All true = AND is true
}

void AndGate::_on_tick() {
    // Gate evaluation happens through connections
}
