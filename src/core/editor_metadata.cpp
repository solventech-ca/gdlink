#include "editor_metadata.h"

#include "brick_registry.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {
// Host, dimension and menu rules live in each brick's schema (GDLinkBrickRegistry). A name the registry does not know
// (an internal brick in the public build, a legacy alias) is treated as universal.
const char *PROPERTY_TYPES[] = { "bool", "color", "float", "int", "key_capture", "option", "signal_dropdown", "string",
    "text", "variable_name", "vector2", "vector3" };
} // namespace

void GDLinkEditorMetadata::_bind_methods() {
    ClassDB::bind_method(D_METHOD("get_dimension_classification", "brick_type"),
            &GDLinkEditorMetadata::get_dimension_classification);
    ClassDB::bind_method(
            D_METHOD("get_allowed_host_contexts", "brick_type"), &GDLinkEditorMetadata::get_allowed_host_contexts);
    ClassDB::bind_method(D_METHOD("is_compatible_with_host_context", "brick_type", "host_context"),
            &GDLinkEditorMetadata::is_compatible_with_host_context);
    ClassDB::bind_method(D_METHOD("is_visible_for_dimension", "brick_type", "selected_dimension", "host_context"),
            &GDLinkEditorMetadata::is_visible_for_dimension, DEFVAL(""));
    ClassDB::bind_method(
            D_METHOD("evaluate_visible_if", "conditions", "current_props"), &GDLinkEditorMetadata::evaluate_visible_if);
    ClassDB::bind_method(D_METHOD("get_supported_host_contexts"), &GDLinkEditorMetadata::get_supported_host_contexts);
    ClassDB::bind_method(D_METHOD("filter_menu_item_names", "items", "selected_dimension", "host_context"),
            &GDLinkEditorMetadata::filter_menu_item_names, DEFVAL(""));
    ClassDB::bind_method(D_METHOD("get_allowed_connection_targets", "from_category"),
            &GDLinkEditorMetadata::get_allowed_connection_targets);
    ClassDB::bind_method(D_METHOD("is_category_edge_allowed", "from_category", "to_category"),
            &GDLinkEditorMetadata::is_category_edge_allowed);
    ClassDB::bind_method(
            D_METHOD("validate_property_schema", "property_schema"), &GDLinkEditorMetadata::validate_property_schema);
    ClassDB::bind_method(D_METHOD("audit_saved_property_keys", "saved_properties", "property_schema"),
            &GDLinkEditorMetadata::audit_saved_property_keys);
    ClassDB::bind_method(D_METHOD("get_runtime_state_contract"), &GDLinkEditorMetadata::get_runtime_state_contract);
    ClassDB::bind_method(D_METHOD("plan_graph_load", "bricks", "connections"), &GDLinkEditorMetadata::plan_graph_load);
    ClassDB::bind_method(D_METHOD("states_equal", "a", "b"), &GDLinkEditorMetadata::states_equal);
    ClassDB::bind_method(D_METHOD("diff_graph_state", "a", "b"), &GDLinkEditorMetadata::diff_graph_state);
}

bool GDLinkEditorMetadata::_has(const char *const *p_values, int p_count, const String &p_value) const {
    for (int i = 0; i < p_count; i++) {
        if (p_value == p_values[i]) { return true; }
    }
    return false;
}

String GDLinkEditorMetadata::get_dimension_classification(const String &p_brick_type) const {
    const GDLinkBrickSchema *schema = GDLinkBrickRegistry::find_by_name(p_brick_type);
    return schema ? schema->dimension : String("Universal");
}

Array GDLinkEditorMetadata::get_allowed_host_contexts(const String &p_brick_type) const {
    const GDLinkBrickSchema *schema = GDLinkBrickRegistry::find_by_name(p_brick_type);
    if (schema) { return GDLinkBrickRegistry::hosts_of(*schema); }
    Array hosts;
    hosts.push_back(HOST_NODE2D);
    hosts.push_back(HOST_NODE3D);
    hosts.push_back(HOST_CONTROL);
    return hosts;
}

bool GDLinkEditorMetadata::is_compatible_with_host_context(
        const String &p_brick_type, const String &p_host_context) const {
    if (p_host_context.is_empty() || p_host_context == HOST_UNKNOWN) { return true; }
    Array hosts = get_allowed_host_contexts(p_brick_type);
    if (hosts.has(p_host_context)) { return true; }
    if (p_host_context == HOST_CAMERA2D && hosts.has(HOST_NODE2D)) { return true; }
    if (p_host_context == HOST_CAMERA3D && hosts.has(HOST_NODE3D)) { return true; }
    return false;
}

String GDLinkEditorMetadata::_host_context_for_dimension(const String &p_selected_dimension) const {
    if (p_selected_dimension == "2D") { return HOST_NODE2D; }
    if (p_selected_dimension == "3D") { return HOST_NODE3D; }
    if (p_selected_dimension == HOST_CONTROL) { return HOST_CONTROL; }
    return HOST_UNKNOWN;
}

bool GDLinkEditorMetadata::is_visible_for_dimension(
        const String &p_brick_type, const String &p_selected_dimension, const String &p_host_context) const {
    String context = p_host_context.is_empty() ? _host_context_for_dimension(p_selected_dimension) : p_host_context;
    if (context == HOST_NODE2D || context == HOST_CAMERA2D) {
        const GDLinkBrickSchema *schema = GDLinkBrickRegistry::find_by_name(p_brick_type);
        if (schema && schema->hidden_on_node2d) { return false; }
    }
    if (!is_compatible_with_host_context(p_brick_type, context)) { return false; }
    String classification = get_dimension_classification(p_brick_type);
    if (p_selected_dimension == "2D") { return classification != "3D"; }
    if (p_selected_dimension == "3D") { return classification != "2D"; }
    return true;
}

bool GDLinkEditorMetadata::evaluate_visible_if(
        const Dictionary &p_conditions, const Dictionary &p_current_props) const {
    Array keys = p_conditions.keys();
    for (int i = 0; i < keys.size(); i++) {
        const Variant &key = keys[i];
        const Variant &required = p_conditions[key];
        Variant actual = p_current_props.get(key, Variant());

        if (required.get_type() == Variant::ARRAY) {
            Array allowed = required;
            bool matched = false;
            for (int j = 0; j < allowed.size(); j++) {
                if (String(actual) == String(allowed[j])) {
                    matched = true;
                    break;
                }
            }
            if (!matched) { return false; }
        } else if (String(actual) != String(required)) {
            return false;
        }
    }
    return true;
}

Array GDLinkEditorMetadata::get_supported_host_contexts() const {
    Array hosts;
    hosts.push_back(HOST_NODE2D);
    hosts.push_back(HOST_NODE3D);
    hosts.push_back(HOST_CONTROL);
    return hosts;
}

Array GDLinkEditorMetadata::filter_menu_item_names(
        const Array &p_items, const String &p_selected_dimension, const String &p_host_context) const {
    Array result;
    for (int i = 0; i < p_items.size(); i++) {
        const Variant &item = p_items[i];
        if (item.get_type() != Variant::STRING) { continue; }
        String brick_type = item;
        if (brick_type == "---") {
            result.push_back(brick_type);
            continue;
        }
        if (is_visible_for_dimension(brick_type, p_selected_dimension, p_host_context)) {
            result.push_back(brick_type);
        }
    }
    return result;
}

Array GDLinkEditorMetadata::get_allowed_connection_targets(const String &p_from_category) const {
    Array targets;
    if (p_from_category == "Listener") {
        targets.push_back("Gate");
    } else if (p_from_category == "Gate") {
        targets.push_back("Executor");
    }
    return targets;
}

bool GDLinkEditorMetadata::is_category_edge_allowed(const String &p_from_category, const String &p_to_category) const {
    return get_allowed_connection_targets(p_from_category).has(p_to_category);
}

bool GDLinkEditorMetadata::_is_valid_property_type(const String &p_type) const {
    return _has(PROPERTY_TYPES, sizeof(PROPERTY_TYPES) / sizeof(PROPERTY_TYPES[0]), p_type);
}

Array GDLinkEditorMetadata::validate_property_schema(const Dictionary &p_property_schema) const {
    Array errors;
    Array property_names = p_property_schema.keys();
    for (int i = 0; i < property_names.size(); i++) {
        const Variant &property_key = property_names[i];
        String property_name = property_key;
        const Variant &config_value = p_property_schema[property_key];
        if (property_name.is_empty()) {
            errors.push_back("Property schema contains an empty property name");
            continue;
        }
        if (config_value.get_type() != Variant::DICTIONARY) {
            errors.push_back(vformat("%s config must be a Dictionary", property_name));
            continue;
        }

        Dictionary config = config_value;
        String type = config.get("type", "");
        if (type.is_empty()) {
            errors.push_back(vformat("%s is missing a type", property_name));
        } else if (!_is_valid_property_type(type)) {
            errors.push_back(vformat("%s uses unsupported property type '%s'", property_name, type));
        }

        if (type == "option") {
            Variant options = config.get("options", Variant());
            if (options.get_type() != Variant::ARRAY || Array(options).is_empty()) {
                errors.push_back(vformat("%s option property requires a non-empty options Array", property_name));
            }
        }

        if (config.has("visible_if") && config.get("visible_if", Variant()).get_type() != Variant::DICTIONARY) {
            errors.push_back(vformat("%s visible_if must be a Dictionary", property_name));
        }
    }
    return errors;
}

bool GDLinkEditorMetadata::_is_allowed_saved_property_key(
        const String &p_key, const Dictionary &p_property_schema) const {
    if (p_property_schema.has(p_key)) { return true; }

    const char *suffixes[] = { "_var_mode", "_var_scope", "_var_name", "_var_debug", "_var_index",
        "_var_index_var_mode", "_var_index_var_scope", "_var_index_var_name" };
    for (int i = 0; i < 8; i++) {
        String suffix = suffixes[i];
        if (p_key.ends_with(suffix)) {
            String base_key = p_key.substr(0, p_key.length() - suffix.length());
            if (p_property_schema.has(base_key)) { return true; }
        }
    }
    return false;
}

Dictionary GDLinkEditorMetadata::audit_saved_property_keys(
        const Dictionary &p_saved_properties, const Dictionary &p_property_schema) const {
    Array known_keys;
    Array unknown_keys;
    Array variable_binding_keys;
    Array keys = p_saved_properties.keys();
    keys.sort();
    for (int i = 0; i < keys.size(); i++) {
        String key = keys[i];
        if (_is_allowed_saved_property_key(key, p_property_schema)) {
            known_keys.push_back(key);
            if (key.ends_with("_var_mode") || key.ends_with("_var_scope") || key.ends_with("_var_name") ||
                    key.ends_with("_var_debug") || key.ends_with("_var_index") ||
                    key.ends_with("_var_index_var_mode") || key.ends_with("_var_index_var_scope") ||
                    key.ends_with("_var_index_var_name")) {
                variable_binding_keys.push_back(key);
            }
        } else {
            unknown_keys.push_back(key);
        }
    }

    Dictionary result;
    result["known_keys"] = known_keys;
    result["unknown_keys"] = unknown_keys;
    result["variable_binding_keys"] = variable_binding_keys;
    result["ok"] = unknown_keys.is_empty();
    return result;
}

Dictionary GDLinkEditorMetadata::get_runtime_state_contract() const {
    Dictionary motion_type;
    motion_type["MOVE"] = 0;
    motion_type["ROTATE"] = 1;
    motion_type["TOP_DOWN"] = 2;

    Dictionary physics_mode;
    physics_mode["SIMPLE"] = 0;
    physics_mode["FORCE"] = 1;
    physics_mode["VELOCITY"] = 2;
    physics_mode["CHARACTER"] = 3;

    Array listener_state_fields;
    listener_state_fields.push_back("pos_ticks");
    listener_state_fields.push_back("neg_ticks");
    listener_state_fields.push_back("state");
    listener_state_fields.push_back("prev_state");
    listener_state_fields.push_back("first_eval");
    listener_state_fields.push_back("delay_ticks");
    listener_state_fields.push_back("is_on");
    listener_state_fields.push_back("was_pressed");
    listener_state_fields.push_back("is_continuous");
    listener_state_fields.push_back("needs_false_pulses");
    listener_state_fields.push_back("meta");

    Array motion_state_fields;
    motion_state_fields.push_back("jumps_remaining");
    motion_state_fields.push_back("max_jumps_capacity");
    motion_state_fields.push_back("jump_count");
    motion_state_fields.push_back("was_on_floor");
    motion_state_fields.push_back("jump_triggered");
    motion_state_fields.push_back("jump_cooldown");
    motion_state_fields.push_back("last_move_frame");
    motion_state_fields.push_back("horizontal_movement_this_frame");
    motion_state_fields.push_back("physics_pending");
    motion_state_fields.push_back("simple_move_accumulator");
    motion_state_fields.push_back("character_move_accumulator");
    motion_state_fields.push_back("gravity");
    motion_state_fields.push_back("floor_velocity_2d");
    motion_state_fields.push_back("floor_velocity_3d");

    Dictionary contract;
    contract["motion_type"] = motion_type;
    contract["physics_mode"] = physics_mode;
    contract["listener_state_fields"] = listener_state_fields;
    contract["motion_state_fields"] = motion_state_fields;
    return contract;
}

String GDLinkEditorMetadata::_normalize_graph_node_name(const Variant &p_value) const {
    return String(p_value).replace("@", "_");
}

Dictionary GDLinkEditorMetadata::plan_graph_load(const Array &p_bricks, const Array &p_connections) const {
    Array normalized_bricks;
    Dictionary brick_categories;
    Dictionary brick_indices;
    Array duplicate_bricks;
    Array diagnostics;

    for (int i = 0; i < p_bricks.size(); i++) {
        const Variant &brick_value = p_bricks[i];
        if (brick_value.get_type() != Variant::DICTIONARY) {
            diagnostics.push_back(vformat("Brick entry %d is not a Dictionary", i));
            continue;
        }

        Dictionary brick = brick_value;
        String name = _normalize_graph_node_name(brick.get("name", brick.get("id", "")));
        if (name.is_empty()) {
            diagnostics.push_back(vformat("Brick entry %d has no name/id", i));
            continue;
        }

        Dictionary normalized = brick.duplicate(true);
        normalized["name"] = name;
        normalized_bricks.push_back(normalized);

        if (brick_categories.has(name)) {
            duplicate_bricks.push_back(name);
            diagnostics.push_back(vformat("Duplicate brick name '%s'", name));
        }

        brick_categories[name] = String(brick.get("category", ""));
        brick_indices[name] = normalized_bricks.size() - 1;
    }

    Array valid_connections;
    Array invalid_connections;
    Array missing_connections;

    for (int i = 0; i < p_connections.size(); i++) {
        const Variant &conn_value = p_connections[i];
        if (conn_value.get_type() != Variant::DICTIONARY) {
            invalid_connections.push_back(vformat("Connection entry %d is not a Dictionary", i));
            continue;
        }

        Dictionary conn = conn_value;
        String from_name = _normalize_graph_node_name(conn.get("from_brick", conn.get("from", "")));
        String to_name = _normalize_graph_node_name(conn.get("to_brick", conn.get("to", "")));
        int from_port = int(conn.get("from_port", 0));
        int to_port = int(conn.get("to_port", 0));

        if (from_name.is_empty() || to_name.is_empty() || !brick_categories.has(from_name) ||
                !brick_categories.has(to_name)) {
            Dictionary missing;
            missing["from"] = from_name;
            missing["to"] = to_name;
            missing["from_exists"] = brick_categories.has(from_name);
            missing["to_exists"] = brick_categories.has(to_name);
            missing_connections.push_back(missing);
            continue;
        }

        String from_category = brick_categories.get(from_name, "");
        String to_category = brick_categories.get(to_name, "");
        if (!is_category_edge_allowed(from_category, to_category)) {
            Dictionary invalid;
            invalid["from"] = from_name;
            invalid["to"] = to_name;
            invalid["from_category"] = from_category;
            invalid["to_category"] = to_category;
            invalid_connections.push_back(invalid);
            continue;
        }

        Dictionary normalized_conn;
        normalized_conn["from"] = from_name;
        normalized_conn["to"] = to_name;
        normalized_conn["from_brick"] = from_name;
        normalized_conn["to_brick"] = to_name;
        normalized_conn["from_port"] = from_port;
        normalized_conn["to_port"] = to_port;
        valid_connections.push_back(normalized_conn);
    }

    Dictionary result;
    result["bricks"] = normalized_bricks;
    result["connections"] = valid_connections;
    result["brick_categories"] = brick_categories;
    result["brick_indices"] = brick_indices;
    result["duplicate_bricks"] = duplicate_bricks;
    result["missing_connections"] = missing_connections;
    result["invalid_connections"] = invalid_connections;
    result["diagnostics"] = diagnostics;
    result["brick_count"] = normalized_bricks.size();
    result["connection_count"] = valid_connections.size();
    return result;
}

bool GDLinkEditorMetadata::_arrays_equal(const Array &p_a, const Array &p_b) const {
    if (p_a.size() != p_b.size()) { return false; }

    for (int i = 0; i < p_a.size(); i++) {
        if (!_variants_equal(p_a[i], p_b[i])) { return false; }
    }

    return true;
}

bool GDLinkEditorMetadata::_variants_equal(const Variant &p_a, const Variant &p_b) const {
    if (p_a.get_type() != p_b.get_type()) { return false; }

    if (p_a.get_type() == Variant::DICTIONARY) { return states_equal(p_a, p_b); }

    if (p_a.get_type() == Variant::ARRAY) { return _arrays_equal(p_a, p_b); }

    return p_a == p_b;
}

bool GDLinkEditorMetadata::states_equal(const Dictionary &p_a, const Dictionary &p_b) const {
    Array a_keys = p_a.keys();
    if (a_keys.size() != p_b.keys().size()) { return false; }

    for (int i = 0; i < a_keys.size(); i++) {
        const Variant &key = a_keys[i];
        if (!p_b.has(key)) { return false; }
        if (!_variants_equal(p_a[key], p_b[key])) { return false; }
    }

    return true;
}

Dictionary GDLinkEditorMetadata::diff_graph_state(const Dictionary &p_a, const Dictionary &p_b) const {
    Array missing_from_b;
    Array missing_from_a;
    Array changed;

    Array a_keys = p_a.keys();
    a_keys.sort();
    for (int i = 0; i < a_keys.size(); i++) {
        const Variant &key = a_keys[i];
        if (!p_b.has(key)) {
            missing_from_b.push_back(key);
        } else if (!_variants_equal(p_a[key], p_b[key])) {
            changed.push_back(key);
        }
    }

    Array b_keys = p_b.keys();
    b_keys.sort();
    for (int i = 0; i < b_keys.size(); i++) {
        const Variant &key = b_keys[i];
        if (!p_a.has(key)) { missing_from_a.push_back(key); }
    }

    Dictionary result;
    result["equal"] = missing_from_b.is_empty() && missing_from_a.is_empty() && changed.is_empty();
    result["missing_from_b"] = missing_from_b;
    result["missing_from_a"] = missing_from_a;
    result["changed"] = changed;
    return result;
}
