/**
 * NorGate
 */

#include "nor_gate.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(NorGate) {
    s.id("nor").name("NOR").category(LogicBrick::TYPE_GATE).menu("Boolean").menu_slot(105).icon("LinkButton");
    s.menu_tooltip("Passes when none of the connected inputs are active.");
    s.prop_option("gate_type", "NOR", { "AND", "OR", "XOR", "NAND", "NOR" })
            .label("Type")
            .tooltip(
                    "Change the rule without reconnecting inputs. AND needs all, OR needs any, XOR needs exactly one, NAND needs at least one inactive, and NOR needs none active.");
}

void NorGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &NorGate::evaluate); }

NorGate::NorGate() { set_brick_type(TYPE_GATE); }

bool NorGate::evaluate(const Array &input_states) {
    if (input_states.is_empty()) {
        return true; // NOR with no inputs is true
    }

    // NOR: NOT(OR) - true only when ALL inputs are false
    for (int i = 0; i < input_states.size(); i++) {
        if (input_states[i].operator bool()) {
            return false; // Any true = NOR is false
        }
    }
    return true; // All false = NOR is true
}

void NorGate::_on_tick() {
    // Gate evaluation happens through connections
}
