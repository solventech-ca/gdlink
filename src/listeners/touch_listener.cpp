/**
 * TouchListener
 * Reads touch_state, filled by the runtime from input events (GDLinkRuntimeInput::capture_input).
 *
 * touch_state structure:
 *   "active_touches"  : Dictionary<int, Dictionary{position, start_position, start_time_ms}>
 *   "just_pressed"    : Dictionary<int, bool>   -- fingers that started this tick
 *   "just_released"   : Dictionary<int, bool>   -- fingers that ended this tick
 *   "just_tapped"     : Dictionary<int, bool>   -- fingers released quickly (< 300 ms)
 *   "just_swiped"     : Dictionary<int, bool>   -- fingers released after travelling > threshold
 *   "touch_count"     : int                     -- currently active finger count
 *   "pinch_delta"     : float                   -- signed distance change between first two fingers
 *
 * event_type options:  "Tap", "Press", "Release", "Swipe", "Pinch"
 * touch_count property: minimum finger count required (default 1)
 */

#include "touch_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(TouchListener) {
    s.id("touch")
            .name("Touch")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(205)
            .icon("TouchScreenButton");
    s.menu_tooltip(
            "Reacts to touchscreen input and gestures such as tap, swipe, or pinch. Use the event mode to choose what activates it.");
    s.prop_option("event_type", "Tap", { "Tap", "Press", "Release", "Swipe", "Pinch" })
            .label("Event")
            .tooltip("Touch event type");
    s.prop_int("touch_count", 1).label("Touch Count").tooltip("Number of fingers");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void TouchListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &TouchListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &TouchListener::reset_state);
}

TouchListener::TouchListener() {
    _cached_runtime_node = nullptr;
    _was_active = false;
    set_brick_type(TYPE_LISTENER);
}

TouchListener::~TouchListener() { _cached_runtime_node = nullptr; }

bool TouchListener::evaluate() {
    if (!_cached_runtime_node) return false;

    // Read touch_state from the runtime
    Variant ts_variant = _cached_runtime_node->get("touch_state");
    if (ts_variant.get_type() != Variant::DICTIONARY) return false;
    Dictionary touch_state = ts_variant.operator Dictionary();

    String event_type = get_property("event_type").operator String();
    if (event_type.is_empty()) event_type = "Tap";

    int req_count = get_property("touch_count").operator int64_t();
    if (req_count < 1) req_count = 1;

    bool invert = get_property("invert").operator bool();
    bool result = false;

    if (event_type == "Press") {
        // Fire when >= req_count fingers just touched down this tick
        Dictionary just_pressed = touch_state.get("just_pressed", Dictionary()).operator Dictionary();
        result = (just_pressed.size() >= req_count);

    } else if (event_type == "Release") {
        // Fire when >= req_count fingers just lifted this tick
        Dictionary just_released = touch_state.get("just_released", Dictionary()).operator Dictionary();
        result = (just_released.size() >= req_count);

    } else if (event_type == "Tap") {
        // Fire when >= req_count fingers completed a quick tap this tick
        Dictionary just_tapped = touch_state.get("just_tapped", Dictionary()).operator Dictionary();
        result = (just_tapped.size() >= req_count);

    } else if (event_type == "Swipe") {
        // Fire when >= req_count fingers completed a swipe this tick
        Dictionary just_swiped = touch_state.get("just_swiped", Dictionary()).operator Dictionary();
        result = (just_swiped.size() >= req_count);

    } else if (event_type == "Pinch") {
        // Fire when two fingers are active and pinch_delta has a non-trivial change
        double pinch_delta = touch_state.get("pinch_delta", 0.0).operator double();
        int current_count = (int)touch_state.get("touch_count", 0).operator int64_t();
        result = (current_count >= 2 && Math::abs(pinch_delta) > 1.0);
    }

    return invert ? !result : result;
}

void TouchListener::reset_state() { _was_active = false; }

void TouchListener::_on_tick() {
    // Cache the runtime node on first use (parent chain: TouchListener -> manager -> runtime)
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent()); }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}
