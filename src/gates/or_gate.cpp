/**
 * OrGate
 */

#include "or_gate.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(OrGate) {
    s.id("or").name("OR").category(LogicBrick::TYPE_GATE).menu("Boolean").menu_slot(102).icon("LinkButton");
    s.menu_tooltip("Passes when at least one connected input is active.");
    s.prop_option("gate_type", "OR", { "AND", "OR", "XOR", "NAND", "NOR" })
            .label("Type")
            .tooltip(
                    "Change the rule without reconnecting inputs. AND needs all, OR needs any, XOR needs exactly one, NAND needs at least one inactive, and NOR needs none active.");
}

void OrGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &OrGate::evaluate); }

OrGate::OrGate() { set_brick_type(TYPE_GATE); }

bool OrGate::evaluate(const Array &input_states) {
    if (input_states.is_empty()) {
        return false; // OR with no inputs is false
    }

    // OR: ANY input being true is enough
    for (int i = 0; i < input_states.size(); i++) {
        if (input_states[i].operator bool()) {
            return true; // Any true = OR is true
        }
    }
    return false; // None true = OR is false
}

void OrGate::_on_tick() {
    // Gate evaluation happens through connections
}
