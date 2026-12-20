/**
 * AlwaysListener
 */

#include "always_listener.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(AlwaysListener) {
    s.id("always").name("Always").category(LogicBrick::TYPE_LISTENER).menu("Triggers").menu_slot(101).icon("Loop");
    s.menu_tooltip("Sends a steady signal every tick, or a periodic pulse when Pulse and Skip are configured.");
    s.prop_bool("use_pulse_mode", true)
            .label("Pulse")
            .tooltip("If enabled, pulse every N ticks (skip path). If disabled, trigger continuously every tick.");
    s.prop_int("frequency", 0).label("Skip").tooltip("Number of ticks to skip between pulses (0 = no skipping)");
    s.prop_bool("invert", false).label("Invert").tooltip("Invert output (silence until pulse would fire)");
}

void AlwaysListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &AlwaysListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &AlwaysListener::reset_state);
}

AlwaysListener::AlwaysListener() {
    first_eval = true;
    pos_ticks = 0;
    set_brick_type(TYPE_LISTENER);
}

bool AlwaysListener::evaluate() {
    bool use_pulse_mode = get_property("use_pulse_mode").operator bool();
    int frequency = get_property("frequency").operator int64_t();

    // First evaluation always triggers
    if (first_eval) {
        first_eval = false;
        pos_ticks = 0;
        return true;
    }

    // If pulse mode DISABLED, trigger every frame (continuous)
    if (!use_pulse_mode) { return true; }

    // Pulse mode ENABLED: trigger based on frequency (skipped_ticks)
    pos_ticks++;
    if (pos_ticks > frequency) {
        pos_ticks = 0;
        return true;
    }

    return false;
}

void AlwaysListener::reset_state() {
    first_eval = true;
    pos_ticks = 0;
}

void AlwaysListener::_on_tick() {
    bool result = evaluate();
    bool invert = get_property("invert").operator bool();
    if (invert) result = !result;
    if (result) {
        set_state(STATE_ACTIVE);
    } else {
        set_state(STATE_INACTIVE);
    }
}
