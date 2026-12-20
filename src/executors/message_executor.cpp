/**
 * MessageExecutor
 *
 * Sends a message to one target, or to everyone when Target is empty. Delivery goes through the
 * shared GDLinkScheduler at the start of the next logic tick.
 */

#include "message_executor.h"
#include "../core/runtime_tick.h"
#include "../core/brick_schema.h"
#include "../core/scheduler.h"
#include "../core/node_lookup.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <vector>

using namespace godot;

GDLINK_BRICK_SCHEMA(MessageExecutor) {
    s.id("message_executor")
            .name("Message")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(505)
            .icon("ResourcePreloader");
    s.menu_tooltip("Sends a GDLink message on a named subject to other objects. Use a Message listener to receive it.");
    s.prop_string("subject", "").label("Subject").tooltip("Subject to send; Message listeners filter on it");
    s.prop_string("target", "").label("Target").tooltip("Name of the object to send to (empty = every object)");
    s.prop_option("body_type", "Text", { "Text", "Property" })
            .label("Body Type")
            .tooltip("Send the Body text, or the value of the variable named in Body");
    s.prop_string("body", "").label("Body").tooltip("Text to send, or the variable name when Body Type is Property");
    s.prop_option("scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Read the variable from local or global variables")
            .visible_if("body_type", "Property");
}

namespace {

// Names made once (GDLinkTickKeys): a broadcast visits every node of the scene, several lookups each.
Node *find_runtime_child(Node *node) {
    if (!node) { return nullptr; }
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    Node *runtime_child = node->get_node_or_null(k.runtime_path);
    if (runtime_child) { return runtime_child; }
    int child_count = node->get_child_count();
    for (int i = 0; i < child_count; i++) {
        Node *child = node->get_child(i);
        if (child->has_method(k.store_received_message)) { return child; }
    }
    return nullptr;
}

void store_message_on_runtime(Node *runtime_node, const String &subject, const String &body, Node *sender) {
    if (!runtime_node) { return; }
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    if (runtime_node->has_method(k.store_received_message)) {
        runtime_node->call(k.store_received_message, subject, body, sender);
    }
}

void deliver_message(Node *node, const String &subject, const String &body, Node *sender) {
    if (!node) { return; }
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    if (node->has_method(k.on_message)) { node->call(k.on_message, subject, body, sender); }
    Node *runtime_child = find_runtime_child(node);
    if (runtime_child) { store_message_on_runtime(runtime_child, subject, body, sender); }
}

void broadcast_message(Node *node, const String &subject, const String &body, Node *sender) {
    if (!node) { return; }
    if (node->get_name() == GDLinkRuntimeTick::keys().runtime_name) {
        store_message_on_runtime(node, subject, body, sender);
        return;
    }
    deliver_message(node, subject, body, sender);
    int child_count = node->get_child_count();
    for (int i = 0; i < child_count; i++) { broadcast_message(node->get_child(i), subject, body, sender); }
}

// Collect the recipients exactly as deliver_message/broadcast_message would reach them, so the scheduler can
// deliver the message at the start of the next shared tick (snapshot) instead of immediately.
struct Recipients {
    std::vector<uint64_t> runtimes;
    std::vector<uint64_t> hooks;
    void add_runtime(Node *n) {
        const uint64_t id = (uint64_t)n->get_instance_id();
        if (std::find(runtimes.begin(), runtimes.end(), id) == runtimes.end()) runtimes.push_back(id);
    }
    void add_hook(Node *n) {
        const uint64_t id = (uint64_t)n->get_instance_id();
        if (std::find(hooks.begin(), hooks.end(), id) == hooks.end()) hooks.push_back(id);
    }
};

void collect_target(Node *node, Recipients &r) {
    if (!node) return;
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    if (node->has_method(k.on_message)) r.add_hook(node);
    Node *runtime_child = find_runtime_child(node);
    if (runtime_child && runtime_child->has_method(k.store_received_message)) r.add_runtime(runtime_child);
}

void collect_broadcast(Node *node, Recipients &r) {
    if (!node) return;
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    if (node->get_name() == k.runtime_name) {
        if (node->has_method(k.store_received_message)) r.add_runtime(node);
        return;
    }
    collect_target(node, r);
    const int child_count = node->get_child_count();
    for (int i = 0; i < child_count; i++) { collect_broadcast(node->get_child(i), r); }
}

} // namespace

void MessageExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &MessageExecutor::execute);
}

MessageExecutor::MessageExecutor() { set_brick_type(TYPE_EXECUTOR); }

void MessageExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *owner = runtime_node->get_parent();
    if (!owner) return;

    Dictionary props = get_properties();

    String subject = props.get("subject", Variant(String(""))).operator String();
    if (subject.is_empty()) return;

    Variant raw_target = props.get("target", Variant(String("")));
    String to_target = raw_target.operator String();

    String body_type = props.get("body_type", Variant(String("Text"))).operator String();
    String scope = props.get("scope", Variant(String("Local"))).operator String();
    String body_text = props.get("body", Variant(String(""))).operator String();
    String message_body = body_text;

    if (body_type == "Property" && !body_text.is_empty()) {
        if (scope == "Global") {
            Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
            if (globals && globals->has_method("has_variable")) {
                Variant has_var = globals->call("has_variable", body_text);
                if (has_var.operator bool()) {
                    Variant val = globals->call("get_variable", body_text);
                    message_body = val.operator String();
                } else {
                    message_body = "NOT FOUND";
                }
            } else {
                message_body = "GLOBALS NOT AVAILABLE";
            }
        } else {
            Dictionary locals;
            if (owner->has_meta("local_variables")) {
                locals = owner->get_meta("local_variables", Dictionary()).operator Dictionary();
            }
            if (!locals.is_empty() && locals.has(body_text)) {
                Variant val = locals[body_text];
                message_body = val.operator String();
            } else if (!locals.is_empty()) {
                message_body = "ERR: " + body_text;
            } else {
                message_body = "NO LOCAL VARS";
            }
        }
    }

    Node *sender_node = owner;

    if (!to_target.is_empty()) {
        Node *target_node = NodeLookup::find_host_first(to_target, owner);
        if (!target_node) {
            SceneTree *tree = runtime_node->get_tree();
            if (tree && tree->get_root()) { target_node = tree->get_root()->find_child(to_target, true, false); }
        }
        if (target_node) {
            if (GDLinkScheduler *sched = GDLinkScheduler::get_singleton()) {
                Recipients r;
                collect_target(target_node, r);
                sched->queue_message(r.runtimes, r.hooks, subject, message_body, sender_node);
            } else {
                deliver_message(target_node, subject, message_body, sender_node);  // no shared scheduler (direct calls)
            }
        }
        return;
    }

    SceneTree *tree = runtime_node->get_tree();
    if (GDLinkScheduler *sched = GDLinkScheduler::get_singleton()) {
        Recipients r;
        if (tree && tree->get_root()) {
            collect_broadcast(tree->get_root(), r);
        } else {
            collect_target(owner, r);
        }
        sched->queue_message(r.runtimes, r.hooks, subject, message_body, sender_node);
    } else if (tree && tree->get_root()) {
        broadcast_message(tree->get_root(), subject, message_body, sender_node);
    } else {
        deliver_message(owner, subject, message_body, sender_node);
    }
}
