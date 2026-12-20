/**
 * StateExecutor
 */

#include "state_executor.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(StateExecutor) {
    s.id("state_executor")
            .name("State")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(501)
            .icon("GDScript");
    s.menu_tooltip("Changes the runtime's active states so state gates and state-filtered bricks can respond.");
    s.prop_option("mode", "Set State", { "Set State", "Add State", "Remove State" })
            .label("Mode")
            .tooltip("Set: exclusive, Add: OR, Remove: AND-NOT");
    s.prop("state_index", "option", 0)
            .label("State")
            .tooltip("State to modify (state0-state29, including renamed states when available)")
            .hint("option_value_type", "int")
            .hint("state_options", true);
}

void StateExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &StateExecutor::execute);
}

StateExecutor::StateExecutor() { set_brick_type(TYPE_EXECUTOR); }

void StateExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    String mode = get_property("mode").operator String();
    if (mode.is_empty()) mode = "Set State";

    // States are 0..29. The index can come from a variable (a save file, the player), so anything else is refused:
    // shifting by a negative or too-large count is undefined behaviour.
    const int64_t state_index = get_property("state_index").operator int64_t();
    if (state_index < 0 || state_index > 29) {
        UtilityFunctions::push_warning(
                vformat("State executor: state %d is not a State (0-29); nothing changed.", state_index));
        return;
    }
    const uint32_t bit_value = 1u << state_index;

    // Read _pending_state_mask (not state_mask) so several State executors in
    // the same tick chain correctly. The runtime applies the pending mask after
    // every brick has run (deferred state transitions).
    uint32_t current_mask = runtime_node->get("_pending_state_mask");

    if (mode == "Set State") {
        // Replace entire mask with single state
        runtime_node->set("_pending_state_mask", bit_value);
    } else if (mode == "Add State") {
        // Add state to existing mask (OR)
        runtime_node->set("_pending_state_mask", current_mask | bit_value);
    } else if (mode == "Remove State") {
        // Remove state from mask (AND NOT)
        runtime_node->set("_pending_state_mask", current_mask & ~bit_value);
    }
}

void StateExecutor::_on_tick() {
    // Executor activation handled by runtime
}
