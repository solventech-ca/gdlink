/**
 * SignalExecutor
 *
 * Emits a named signal on the game object (parent of runtime node).
 */

#include "signal_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SignalExecutor) {
    s.id("signal_executor")
            .name("Signal")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(506)
            .icon("Signal");
    s.menu_tooltip("Emits a Godot signal on this object or a chosen target node when activated.");
    s.prop_string("signal_name", "")
            .label("Signal Name")
            .tooltip("Name of the signal to emit. Cannot be bound to a variable.")
            .hint("no_vl", true);
    s.prop_string("parameters", "[]").label("Parameters").tooltip("Array of arguments (e.g. [1, 'text'])");
    s.prop_string("target_node", "").label("Target Node").tooltip("Node to emit from (empty = self)");
}

namespace {

Node *resolve_signal_target(Node *context, const String &identifier) {
    if (!context) { return nullptr; }
    if (identifier.is_empty() || identifier == "self") { return context; }

    SceneTree *tree = context->get_tree();
    if (identifier.begins_with("/")) {
        return tree ? tree->get_root()->get_node_or_null(NodePath(identifier)) : nullptr;
    }
    if (identifier.contains("/")) { return context->get_node_or_null(NodePath(identifier)); }

    if (tree && tree->get_current_scene()) {
        Node *found = tree->get_current_scene()->find_child(identifier, true, false);
        if (found) { return found; }
    }
    return context->find_child(identifier, true, false);
}

} // namespace

void SignalExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SignalExecutor::execute);
}

SignalExecutor::SignalExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SignalExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String signal_name = props.get("signal_name", "").operator String();
    String target_identifier = props.get("target_node", "").operator String();
    target = resolve_signal_target(target, target_identifier);
    if (!target) { return; }

    if (!signal_name.is_empty() && target->has_signal(signal_name)) { target->emit_signal(signal_name); }
}
