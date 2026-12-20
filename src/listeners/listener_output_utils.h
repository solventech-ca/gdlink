#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {

inline String gdlink_listener_output_key(const Dictionary &props, const String &explicit_property,
        const String &prefix_property, const String &suffix, const String &fallback_prefix) {
    String explicit_name = props.get(explicit_property, "").operator String().strip_edges();
    if (!explicit_name.is_empty()) { return explicit_name; }

    Variant prefix_variant = props.get(prefix_property, Variant());
    String prefix = prefix_variant.get_type() == Variant::NIL ? fallback_prefix : prefix_variant.operator String();
    prefix = prefix.strip_edges();
    if (prefix.is_empty()) { return String(); }
    return prefix + "_" + suffix;
}

inline void gdlink_store_listener_value(
        Node *runtime_node, Node *target, bool use_global_scope, const String &key, const Variant &value) {
    if (key.strip_edges().is_empty()) { return; }

    if (use_global_scope) {
        if (!runtime_node) { return; }
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) { globals->call("set_variable", key, value); }
        return;
    }

    if (!target) { return; }
    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[key] = value;
    target->set_meta("local_variables", local_vars);
}

} // namespace godot
