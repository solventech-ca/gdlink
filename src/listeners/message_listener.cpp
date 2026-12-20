/**
 * MessageListener
 */

#include "message_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(MessageListener) {
    s.id("message_listener")
            .name("Message")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Logic")
            .menu_slot(405)
            .menu_separator()
            .icon("ResourcePreloader");
    s.menu_tooltip("Receives GDLink messages on a subject sent by a Message executor.");
    s.prop_string("subject", "")
            .label("Subject Filter")
            .tooltip("Only react to messages with this subject (empty = any subject)");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void MessageListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate", "received_messages"), &MessageListener::evaluate);
}

MessageListener::MessageListener() {
    _cached_runtime_node = nullptr;
    set_brick_type(TYPE_LISTENER);
}

MessageListener::~MessageListener() { _cached_runtime_node = nullptr; }

bool MessageListener::evaluate(const Array &received_messages) {
    String expected_subject = get_property("subject").operator String();
    bool invert = get_property("invert").operator bool();

    if (received_messages.is_empty()) { return invert; }

    // If no subject specified, trigger on any message
    if (expected_subject.is_empty()) { return !invert; }

    // Check for matching message subject
    for (int i = 0; i < received_messages.size(); i++) {
        Dictionary msg = received_messages[i];
        String subject = msg.get("subject", "");
        if (subject == expected_subject) { return !invert; }
    }

    return invert;
}

void MessageListener::_on_tick() {
    // Cache the runtime node (parent of manager)
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = cpp_mgr->get_parent(); }
    }

    if (_cached_runtime_node) {
        Array received;
        if (_cached_runtime_node->has_method("_get_received_messages")) {
            Variant result = _cached_runtime_node->call("_get_received_messages");
            if (result.get_type() == Variant::ARRAY) { received = result; }
        }
        if (received.is_empty()) {
            Variant direct = _cached_runtime_node->get("received_messages");
            if (direct.get_type() == Variant::ARRAY) { received = direct; }
        }
        if (evaluate(received)) {
            set_state(STATE_ACTIVE);
        } else {
            set_state(STATE_INACTIVE);
        }
    } else {
        set_state(STATE_INACTIVE);
    }
}
