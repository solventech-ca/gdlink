/**
 * SignalListener
 *
 * The runtime connects the signals (GDLinkRuntimeInput::setup_signal_listeners); when one fires it sets
 * signal_triggers[listener_id] = true. This listener reads the latch and clears it each tick.
 */

#include "signal_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SignalListener) {
    s.id("signal_listener")
            .name("Signal")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Logic")
            .menu_slot(406)
            .icon("Signal");
    s.menu_tooltip(
            "Reacts when the chosen Godot node emits a signal, such as a button press or a completed animation.");
    s.prop_string("target_node", "")
            .label("Target Node")
            .tooltip("Node to listen to (empty = self). Specify first to see available signals.");
    s.prop("signal_name", "signal_dropdown", "")
            .label("Signal Name")
            .tooltip("Signal to connect to (populated from target node)");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void SignalListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &SignalListener::evaluate); }

SignalListener::SignalListener() {
    _cached_runtime_node = nullptr;
    set_brick_type(TYPE_LISTENER);
}

SignalListener::~SignalListener() { _cached_runtime_node = nullptr; }

bool SignalListener::evaluate() {
    if (!_cached_runtime_node) return false;

    Dictionary props = get_properties();
    String signal_name = props.get("signal_name", "").operator String();
    bool invert = props.get("invert", false).operator bool();

    if (signal_name.is_empty()) return invert;

    // Read signal_triggers dict from runtime node
    // Dictionary is ref-counted: clearing an entry here clears it on the runtime
    Dictionary signal_triggers = _cached_runtime_node->get("signal_triggers").operator Dictionary();
    String brick_id = get_name();

    bool triggered = signal_triggers.get(brick_id, false).operator bool();

    // Clear the one-shot latch after reading
    if (triggered) { signal_triggers[brick_id] = false; }

    return triggered != invert;
}

void SignalListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent()); }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}
