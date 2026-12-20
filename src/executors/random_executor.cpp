/**
 * RandomExecutor
 *
 * Modes: Integer Range, Float Range, Boolean, Choice List
 * Stores result in local_variables metadata on target node.
 */

#include "random_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

// A uniform whole number in [0, p_span] (inclusive) from the engine RNG, without modulo bias. Spans below 2^32 take one
// 32-bit draw (the same value randi() % n gave before, except for the rare redraw); wider spans take two.
uint64_t random_offset(uint64_t p_span) {
    if (p_span <= 0xFFFFFFFFull) {
        const uint64_t n = p_span + 1;  // 1 .. 2^32
        const uint64_t threshold = (0x100000000ull - n) % n;  // draws below this would favour low values
        uint64_t r;
        do { r = (uint64_t)(uint32_t)UtilityFunctions::randi(); } while (r < threshold);
        return r % n;
    }
    auto draw64 = []() {
        return ((uint64_t)(uint32_t)UtilityFunctions::randi() << 32) | (uint64_t)(uint32_t)UtilityFunctions::randi();
    };
    if (p_span == UINT64_MAX) return draw64();
    const uint64_t n = p_span + 1;
    const uint64_t threshold = (0 - n) % n;  // 2^64 mod n
    uint64_t r;
    do { r = draw64(); } while (r < threshold);
    return r % n;
}

}  // namespace

GDLINK_BRICK_SCHEMA(RandomExecutor) {
    s.id("random_executor")
            .name("Random")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(504)
            .icon("RandomNumberGenerator");
    s.menu_tooltip(
            "Generates a random value and stores it in a variable, for example to vary loot or other game behavior.");
    s.prop_option("random_mode", "Integer Range", { "Integer Range", "Float Range", "Boolean", "Choice List" })
            .label("Mode")
            .tooltip("Type of random value");
    s.prop_int("int_min", 1)
            .label("Min")
            .tooltip("Minimum value")
            .visible_if("random_mode", gdl_array({ "Integer Range", "Float Range" }))
            .pack_group("rng");
    s.prop_int("int_max", 10)
            .label("Max")
            .tooltip("Maximum value")
            .visible_if("random_mode", gdl_array({ "Integer Range", "Float Range" }))
            .pack_group("rng");
    s.prop_variable("variable_name", "random_value")
            .label("Variable")
            .tooltip("Variable to store result")
            .hint("variable_scope_fixed", "Local");
    s.prop_string("choices", "A,B,C")
            .label("Choices")
            .tooltip("Comma-separated values to pick from")
            .visible_if("random_mode", "Choice List");
}

void RandomExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &RandomExecutor::execute);
}

RandomExecutor::RandomExecutor() { set_brick_type(TYPE_EXECUTOR); }

void RandomExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();

    String mode = props.get("random_mode", "Integer Range").operator String();
    String variable_name = props.get("variable_name", "random_value").operator String();
    bool variable_debug = props.get("variable_name_var_debug", false).operator bool();

    Variant random_value;

    if (mode == "Integer Range") {
        // The bounds are 64-bit like every Integer property; the span is worked out unsigned so no pair overflows.
        const int64_t min_val = (int64_t)props.get("int_min", 1);
        int64_t max_val = (int64_t)props.get("int_max", 10);
        if (max_val < min_val) max_val = min_val;
        const uint64_t span = (uint64_t)max_val - (uint64_t)min_val;
        random_value = (int64_t)((uint64_t)min_val + random_offset(span));
    } else if (mode == "Float Range") {
        double min_val = (double)props.get("int_min", 0);
        double max_val = (double)props.get("int_max", 1);
        random_value = UtilityFunctions::randf_range(min_val, max_val);
    } else if (mode == "Boolean") {
        random_value = UtilityFunctions::randf() < 0.5;
    } else if (mode == "Choice List") {
        String choice_str = props.get("choices", "A,B,C").operator String();
        PackedStringArray choices = choice_str.split(",");
        if (choices.size() > 0) {
            const int64_t idx = (int64_t)random_offset((uint64_t)choices.size() - 1);
            random_value = choices[idx].strip_edges();
        }
    }

    // Store result in local_variables metadata
    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    random_value = LogicBrick::clamp_local_value(target, variable_name, random_value);
    local_vars[variable_name] = random_value;
    target->set_meta("local_variables", local_vars);
    if (variable_debug) {
        LogicBrick::log_variable_debug(
                runtime_node, this, "variable_name", "Local", variable_name, random_value, false, "write");
    }
}
