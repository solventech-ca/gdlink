#include "persistence_validator.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <vector>

using namespace godot;

void GDLinkPersistenceValidator::_bind_methods() {
    ClassDB::bind_method(
            D_METHOD("compute_state_hash", "bricks", "connections"), &GDLinkPersistenceValidator::compute_state_hash);
    ClassDB::bind_method(D_METHOD("sanitize_connections", "bricks", "connections"),
            &GDLinkPersistenceValidator::sanitize_connections);
}

String GDLinkPersistenceValidator::_variant_to_string(const Variant &p_value) const {
    return UtilityFunctions::str(p_value);
}

bool GDLinkPersistenceValidator::_is_category_edge_allowed(
        const String &p_from_category, const String &p_to_category) const {
    if (p_from_category == "Listener") { return p_to_category == "Gate"; }
    if (p_from_category == "Gate") { return p_to_category == "Executor"; }
    return false;
}

int64_t GDLinkPersistenceValidator::compute_state_hash(const Array &p_bricks, const Array &p_connections) const {
    if (p_bricks.is_empty() && p_connections.is_empty()) { return 0; }

    std::vector<Dictionary> sorted_bricks;
    sorted_bricks.reserve(p_bricks.size());
    for (int i = 0; i < p_bricks.size(); i++) {
        const Variant &brick_value = p_bricks[i];
        if (brick_value.get_type() == Variant::DICTIONARY) { sorted_bricks.push_back(brick_value); }
    }

    std::sort(sorted_bricks.begin(), sorted_bricks.end(), [](const Dictionary &a, const Dictionary &b) {
        return String(a.get("name", "")) < String(b.get("name", ""));
    });

    std::vector<String> parts;
    for (const Dictionary &brick : sorted_bricks) {
        String brick_type = String(brick.get("brick_type", brick.get("type", "")));
        parts.push_back(vformat("B|%s|%s|%s|%s", String(brick.get("name", "")), String(brick.get("category", "")),
                brick_type, _variant_to_string(brick.get("enabled", true))));

        Dictionary props = brick.get("properties", Dictionary());
        Array prop_keys = props.keys();
        prop_keys.sort();
        for (int i = 0; i < prop_keys.size(); i++) {
            const Variant &key = prop_keys[i];
            parts.push_back(vformat("P|%s|%s", _variant_to_string(key), _variant_to_string(props[key])));
        }
    }

    std::vector<Dictionary> sorted_connections;
    sorted_connections.reserve(p_connections.size());
    for (int i = 0; i < p_connections.size(); i++) {
        const Variant &conn_value = p_connections[i];
        if (conn_value.get_type() == Variant::DICTIONARY) { sorted_connections.push_back(conn_value); }
    }

    std::sort(sorted_connections.begin(), sorted_connections.end(), [](const Dictionary &a, const Dictionary &b) {
        String a_key = String(a.get("from_brick", "")) + String(a.get("to_brick", ""));
        String b_key = String(b.get("from_brick", "")) + String(b.get("to_brick", ""));
        return a_key < b_key;
    });

    for (const Dictionary &conn : sorted_connections) {
        parts.push_back(vformat("C|%s|%s", String(conn.get("from_brick", "")), String(conn.get("to_brick", ""))));
    }

    String canonical;
    for (int i = 0; i < static_cast<int>(parts.size()); i++) {
        if (i > 0) { canonical += "\n"; }
        canonical += parts[i];
    }
    return canonical.hash();
}

Dictionary GDLinkPersistenceValidator::sanitize_connections(const Array &p_bricks, const Array &p_connections) const {
    Dictionary brick_names;
    Dictionary brick_categories;
    for (int i = 0; i < p_bricks.size(); i++) {
        const Variant &brick_value = p_bricks[i];
        if (brick_value.get_type() != Variant::DICTIONARY) { continue; }
        Dictionary brick = brick_value;
        String brick_name = brick.get("name", "");
        String brick_id = brick.get("id", "");
        String brick_category = brick.get("category", "");
        if (!brick_name.is_empty()) {
            brick_names[brick_name] = true;
            brick_categories[brick_name] = brick_category;
        }
        if (!brick_id.is_empty()) {
            brick_names[brick_id] = true;
            brick_categories[brick_id] = brick_category;
        }
    }

    int stale_count = 0;
    int invalid_count = 0;
    Array clean_connections;
    for (int i = 0; i < p_connections.size(); i++) {
        const Variant &conn_value = p_connections[i];
        if (conn_value.get_type() != Variant::DICTIONARY) {
            invalid_count++;
            continue;
        }
        Dictionary conn = conn_value;
        String from_name = conn.get("from_brick", "");
        String to_name = conn.get("to_brick", "");
        if (!brick_names.has(from_name) || !brick_names.has(to_name)) {
            stale_count++;
            continue;
        }

        String from_category = brick_categories.get(from_name, "");
        String to_category = brick_categories.get(to_name, "");
        if (_is_category_edge_allowed(from_category, to_category)) {
            clean_connections.push_back(conn);
        } else {
            invalid_count++;
        }
    }

    Dictionary result;
    result["clean_connections"] = clean_connections;
    result["stale_stripped"] = stale_count;
    result["invalid_stripped"] = invalid_count;
    return result;
}
