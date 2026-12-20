/**
 * FilterUtils - Shared filter matching for the Collision, Near, Radar and Ray listeners
 */

#ifndef FILTER_UTILS_H
#define FILTER_UTILS_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace godot {

class FilterUtils {
public:
    static bool matches_filter(
            Node *node, const String &type, const String &target_name, const String &property_value) {
        if (type == "Any") return true;

        if (type == "Object Name") {
            if (target_name.is_empty()) return false;
            if (target_name.ends_with("*")) { return node->get_name().begins_with(target_name.trim_suffix("*")); }
            return node->get_name() == target_name;
        }

        if (type == "Group") {
            if (target_name.is_empty()) return false;
            return node->is_in_group(target_name);
        }

        if (type == "Property" || type == "Variable") { return check_property(node, target_name, property_value); }

        return false;
    }

    static bool matches_filter_dict(Node *node, const String &type, const Dictionary &properties) {
        String target_name = properties.get("target_name", "").operator String();
        if (type == "Group") { target_name = properties.get("group_name", "").operator String(); }
        String prop_name = properties.get("property_name", "").operator String();
        String prop_val = properties.get("property_value", "").operator String();

        if (type == "Property" || type == "Variable") { return check_property(node, prop_name, prop_val); }

        return matches_filter(node, type, target_name, "");
    }

    static bool check_property(Node *node, const String &property_name, const String &expected_value = "") {
        if (property_name.is_empty()) return false;

        // 1. Check direct metadata
        if (node->has_meta(property_name)) {
            if (expected_value.is_empty()) return true;
            return String(node->get_meta(property_name)) == expected_value;
        }

        // 2. Check local variables dict
        if (node->has_meta("local_variables")) {
            Dictionary local_vars = node->get_meta("local_variables").operator Dictionary();
            if (local_vars.has(property_name)) {
                if (expected_value.is_empty()) return true;
                return String(local_vars[property_name]) == expected_value;
            }
        }

        return false;
    }
};

} // namespace godot

#endif // FILTER_UTILS_H
