/**
 * StateGate
 *
 * The State gate passes when the global runtime state mask intersects
 * with the gate's configured state_mask property.
 *
 * Rule: passes when (global state_mask & state_mask property, default 1) != 0.
 *
 * In the C++ LGE pipeline, the manager calls evaluate(input_states)
 * on every gate. The StateGate ignores input_states and instead
 * reads its own "state_mask" property, then compares against
 * the global_state_mask stored in the parent LogicBrickManager.
 *
 * Note: The manager's check_state_mask() already filters bricks by
 * their inherited state_mask (the per-brick filter). The State Gate's
 * evaluate() performs the *gate-level* state check, which is conceptually
 * the same comparison but lives in the gate evaluation path so that
 * the LGE pipeline can properly propagate or block downstream bricks.
 */

#include "state_gate.h"
#include "../core/brick_schema.h"
#include "../core/logic_brick_manager.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(StateGate) {
    s.id("state_gate").name("State").category(LogicBrick::TYPE_GATE).menu("Logic").menu_slot(202).icon("GDScript");
    s.menu_tooltip("Allows the connected logic to run in the selected runtime states.");
    s.prop("state_mask", "state_mask", 1)
            .label("States")
            .tooltip("Select one or more states that allow this State gate to pass");
}

void StateGate::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &StateGate::evaluate); }

StateGate::StateGate() { set_brick_type(TYPE_GATE); }

bool StateGate::evaluate(const Array &input_states) {
    // State gate ignores input_states — it checks runtime state mask
    // Get the required mask from this brick's properties
    int required_mask = get_property("state_mask").operator int64_t();
    if (required_mask == 0) {
        required_mask = 1; // Default: state 0 (bit 0)
    }

    // Walk up to find the LogicBrickManager parent to get global state
    Node *parent = get_parent();
    LogicBrickManager *manager = Object::cast_to<LogicBrickManager>(parent);
    if (manager) {
        uint32_t global_mask = manager->get_global_state();
        return (global_mask & (uint32_t)required_mask) != 0;
    }

    // Fallback: if no manager found, use own state_mask vs required
    // (This shouldn't happen in normal LGE pipeline)
    return (get_state_mask() & (uint32_t)required_mask) != 0;
}

void StateGate::_on_tick() {
    // Gate evaluation happens through connections in the LGE pipeline
}
