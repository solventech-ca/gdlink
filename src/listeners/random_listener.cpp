/**
 * RandomListener
 */

#include "random_listener.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(RandomListener) {
    s.id("random_listener")
            .name("Random")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Logic")
            .menu_slot(402)
            .icon("RandomNumberGenerator");
    s.menu_tooltip("Rolls a chance each logic tick and activates when the roll succeeds.");
    s.prop_float("chance", 50.0)
            .label("Chance (%)")
            .tooltip("Probability of triggering (0-100%) each tick")
            .min(0.0)
            .max(100.0);
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void RandomListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &RandomListener::evaluate); }

RandomListener::RandomListener() { set_brick_type(TYPE_LISTENER); }

bool RandomListener::evaluate() {
    Dictionary props = get_properties();
    bool has_chance_property = props.has("chance");
    double chance = get_property("chance").operator double();
    if (!has_chance_property) {
        chance = 50.0;  // Designer never configured the slider
    }
    chance = Math::clamp(chance, 0.0, 100.0);

    bool invert = get_property("invert").operator bool();

    // Generate random roll 0-100
    double roll = UtilityFunctions::randf() * 100.0;

    // Check if roll is within chance threshold
    bool result = roll <= chance;

    // Apply invert
    return invert ? !result : result;
}

void RandomListener::_on_tick() {
    if (evaluate()) {
        set_state(STATE_ACTIVE);
    } else {
        set_state(STATE_INACTIVE);
    }
}
