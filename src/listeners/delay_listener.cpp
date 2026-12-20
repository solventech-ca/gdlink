/**
 * DelayListener
 */

#include "delay_listener.h"
#include <godot_cpp/core/class_db.hpp>
#include "../core/brick_schema.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(DelayListener) {
    s.id("delay").name("Delay").category(LogicBrick::TYPE_LISTENER).menu("Triggers").menu_slot(102).icon("Time");
    s.menu_tooltip(
            "Waits a set number of logic ticks before sending a pulse. Use Repeat with a positive duration to send it again.");
    s.prop_int("delay", 60)
            .min(0)
            .label("Delay")
            .tooltip("Number of logic ticks to wait before sending the first pulse. Zero triggers on the first tick.")
            .pack_group("del");
    s.prop_int("duration", 0)
            .min(0)
            .label("Dur")
            .tooltip(
                    "With Repeat enabled, how many ticks to hold the on phase before resetting. Zero sends one pulse after the delay and never resets.")
            .pack_group("del");
    s.prop_bool("repeat", false)
            .label("Repeat")
            .tooltip(
                    "Runs the delay again after a nonzero duration ends. Each cycle sends a pulse only when its on phase begins.");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void DelayListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &DelayListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &DelayListener::reset_state);
}

DelayListener::DelayListener() {
    delay_ticks = 0;
    was_on = false;
    set_brick_type(TYPE_LISTENER);
}

bool DelayListener::evaluate() {
    Dictionary props = get_properties();
    bool has_delay_property = props.has("delay");
    int delay = get_property("delay").operator int64_t();
    if (!has_delay_property) {
        delay = 60;  // Designer never changed it
    }
    if (delay < 0) { delay = 0; }

    int duration = get_property("duration").operator int64_t();
    bool repeat = get_property("repeat").operator bool();

    bool is_on = false;
    bool just_reset = false;

    // Determine current state based on tick count
    if (delay_ticks < delay) {
        // OFF period - waiting for delay
        is_on = false;
    } else if (duration > 0) {
        // Has duration specified
        if (delay_ticks < delay + duration) {
            // ON period
            is_on = true;
        } else {
            // Past duration
            is_on = false;
            if (repeat) {
                just_reset = true;  // Mark that we're resetting
            }
        }
    } else {
        // No duration (duration=0) = stay ON forever after delay
        is_on = true;
    }

    // Handle reset AFTER evaluation but BEFORE incrementing
    if (just_reset) {
        delay_ticks = -1;  // Will become 0 after increment
        was_on = false;    // Force off state
    }

    // Increment tick counter
    delay_ticks++;

    // Trigger only when turning ON (positive pulse), not when turning OFF
    // Never trigger on reset frame
    bool trigger = is_on && !was_on && !just_reset;

    // Update state for next frame
    if (!just_reset) { was_on = is_on; }

    return trigger;
}

void DelayListener::reset_state() {
    delay_ticks = 0;
    was_on = false;
}

void DelayListener::_on_tick() {
    if (evaluate()) {
        set_state(STATE_ACTIVE);
    } else {
        set_state(STATE_INACTIVE);
    }
}
