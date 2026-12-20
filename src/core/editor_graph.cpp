#include "editor_graph.h"

#include "brick_registry.h"
#include "value_parse.h"

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

// GDScript str(): String / StringName as text, anything else stringified.
String as_text(const Variant &p_value) {
    if (p_value.get_type() == Variant::STRING || p_value.get_type() == Variant::STRING_NAME) return p_value;
    return p_value.stringify();
}

// GDScript int() of a port value.
int64_t as_int(const Variant &p_value) {
    switch (p_value.get_type()) {
        case Variant::NIL: return 0;
        case Variant::BOOL: return (bool)p_value ? 1 : 0;
        case Variant::INT: return (int64_t)p_value;
        case Variant::FLOAT: return (int64_t)(double)p_value;
        case Variant::STRING:
        case Variant::STRING_NAME: return String(p_value).to_int();
        default: return (int64_t)p_value;
    }
}

Dictionary save_edge(const Dictionary &p_conn) {
    Dictionary out;
    out["from_brick"] = p_conn.get("from_node", "");
    out["from_port"] = p_conn.get("from_port", 0);
    out["to_brick"] = p_conn.get("to_node", "");
    out["to_port"] = p_conn.get("to_port", 0);
    return out;
}

bool flag(const Dictionary &p_map, const Variant &p_name) {
    const String name = as_text(p_name);
    return p_map.has(name) && (bool)p_map[name];
}

} // namespace

void GDLinkEditorGraph::_bind_methods() {
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("connection_key", "from", "from_port", "to", "to_port"),
            &GDLinkEditorGraph::connection_key);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("merge_save_connections", "visible", "hidden", "persisted", "explicit_removals", "brick_ids"),
            &GDLinkEditorGraph::merge_save_connections);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("snapshot_connections", "visible", "hidden"),
            &GDLinkEditorGraph::snapshot_connections);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("snapshot_brick", "position_offset", "metas"),
            &GDLinkEditorGraph::snapshot_brick);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("snapshot_graph", "nodes", "visible", "hidden", "state_metadata"),
            &GDLinkEditorGraph::snapshot_graph);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("partition_by_visibility", "edges", "node_visible"),
            &GDLinkEditorGraph::partition_by_visibility);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("partition_by_user_hidden", "edges", "user_hidden"),
            &GDLinkEditorGraph::partition_by_user_hidden);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("apply_state_mask", "selected", "operation", "state_index"), &GDLinkEditorGraph::apply_state_mask);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("flow_sweep_design_path", "edges", "categories", "selected", "limit"),
            &GDLinkEditorGraph::flow_sweep_design_path);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("rename_variable_references", "records", "scope", "old_name", "new_name"),
            &GDLinkEditorGraph::rename_variable_references);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("collect_variable_references", "bricks"),
            &GDLinkEditorGraph::collect_variable_references);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("plan_clipboard_variables", "payload", "existing_local", "existing_global"),
            &GDLinkEditorGraph::plan_clipboard_variables);
    ClassDB::bind_static_method("GDLinkEditorGraph",
            D_METHOD("plan_paste", "payload", "new_ids", "state_index", "existing_names"),
            &GDLinkEditorGraph::plan_paste);
    ClassDB::bind_static_method("GDLinkEditorGraph", D_METHOD("parse_value", "text"), &GDLinkEditorGraph::parse_value);
}

Variant GDLinkEditorGraph::parse_value(const String &p_text) {
    bool ok = false;
    return ValueParse::parse(p_text, ok);  // NIL when the text names an object or is not a value
}

String GDLinkEditorGraph::connection_key(
        const Variant &p_from, const Variant &p_from_port, const Variant &p_to, const Variant &p_to_port) {
    return vformat("%s:%d->%s:%d", as_text(p_from), as_int(p_from_port), as_text(p_to), as_int(p_to_port));
}

Array GDLinkEditorGraph::merge_save_connections(const Array &p_visible, const Array &p_hidden, const Array &p_persisted,
        const Dictionary &p_explicit_removals, const Array &p_brick_ids) {
    // The current edges (visible then hidden; a duplicate is kept), grouped by key in first-seen order.
    Array current;
    for (int64_t i = 0; i < p_visible.size(); i++) current.push_back(save_edge(p_visible[i]));
    for (int64_t i = 0; i < p_hidden.size(); i++) current.push_back(save_edge(p_hidden[i]));
    Dictionary current_by_key;  // key -> Array of current edges with that key
    for (int64_t i = 0; i < current.size(); i++) {
        const Dictionary c = current[i];
        const String key = connection_key(c["from_brick"], c["from_port"], c["to_brick"], c["to_port"]);
        if (!current_by_key.has(key)) current_by_key[key] = Array();
        Array group = current_by_key[key];
        group.push_back(c);
    }

    Dictionary brick_ids;
    for (int64_t i = 0; i < p_brick_ids.size(); i++) brick_ids[as_text(p_brick_ids[i])] = true;

    // Stored order first: the runtime fires a brick's outputs in saved order, so a save must not reorder the edges the
    // graph already had (GraphEdit's connection list order is not the stored order). A stored edge that is current is
    // written where it was; one GraphEdit does not show (another State, a transition) is carried forward unless the
    // user disconnected it or an endpoint is gone (copied as stored). Edges new since the last save follow, in current
    // order.
    Array connections;
    Dictionary emitted;
    for (int64_t i = 0; i < p_persisted.size(); i++) {
        const Dictionary old = p_persisted[i];
        const String from_name = as_text(old.get("from_brick", ""));
        const String to_name = as_text(old.get("to_brick", ""));
        const String key = connection_key(from_name, old.get("from_port", 0), to_name, old.get("to_port", 0));
        if (emitted.has(key)) continue;
        if (current_by_key.has(key)) {
            const Array group = current_by_key[key];
            for (int64_t j = 0; j < group.size(); j++) connections.push_back(group[j]);
            emitted[key] = true;
            continue;
        }
        if (p_explicit_removals.has(key)) continue;
        if (brick_ids.has(from_name) && brick_ids.has(to_name)) {
            connections.push_back(old.duplicate());
            emitted[key] = true;
        }
    }
    for (int64_t i = 0; i < current.size(); i++) {
        const Dictionary c = current[i];
        const String key = connection_key(c["from_brick"], c["from_port"], c["to_brick"], c["to_port"]);
        if (emitted.has(key)) continue;
        const Array group = current_by_key[key];
        for (int64_t j = 0; j < group.size(); j++) connections.push_back(group[j]);
        emitted[key] = true;
    }
    return connections;
}

Array GDLinkEditorGraph::snapshot_connections(const Array &p_visible, const Array &p_hidden) {
    Array out;
    Dictionary seen;
    const Array lists[2] = { p_visible, p_hidden };
    for (const Array &list : lists) {
        for (int64_t i = 0; i < list.size(); i++) {
            const Dictionary conn = list[i];
            const Variant from = conn.get("from_node", "");
            const Variant from_port = conn.get("from_port", 0);
            const Variant to = conn.get("to_node", "");
            const Variant to_port = conn.get("to_port", 0);
            const String key = connection_key(from, from_port, to, to_port);
            if (seen.has(key)) continue;
            seen[key] = true;
            Dictionary edge;
            edge["from"] = from;
            edge["from_port"] = from_port;
            edge["to"] = to;
            edge["to_port"] = to_port;
            out.push_back(edge);
        }
    }
    return out;
}

Dictionary GDLinkEditorGraph::snapshot_brick(const Vector2 &p_position_offset, const Dictionary &p_metas) {
    Variant category = p_metas.get("brick_category", "");
    if (as_text(category).is_empty()) category = p_metas.get("category", "");
    const Dictionary props = p_metas.get("properties", Dictionary());
    Dictionary out;
    out["position_offset"] = p_position_offset;
    out["properties"] = props.duplicate(true);
    out["debug_verbose"] = p_metas.has("debug_verbose") ? p_metas["debug_verbose"] : props.get("verbose", false);
    out["brick_type"] = p_metas.get("brick_type", "");
    out["brick_category"] = category;
    out["category"] = category;
    out["brick_color"] = p_metas.has("brick_color") ? p_metas["brick_color"] : Variant();
    out["state_mask"] = props.get("state_mask", 1);
    out["brick_name"] = p_metas.get("brick_name", "");
    out["enabled"] = p_metas.get("enabled", true);
    out["expanded"] = p_metas.get("expanded", false);
    out["user_hidden"] = p_metas.get("user_hidden", false);
    if (p_metas.get("global", Variant()).get_type() == Variant::DICTIONARY &&
            !Dictionary(p_metas["global"]).is_empty()) {
        out["global"] = Dictionary(p_metas["global"]).duplicate(true);  // Global brick group
    }
    return out;
}

Dictionary GDLinkEditorGraph::snapshot_graph(
        const Array &p_nodes, const Array &p_visible, const Array &p_hidden, const Dictionary &p_state_metadata) {
    Dictionary state;
    for (int64_t i = 0; i < p_nodes.size(); i++) {
        const Dictionary node = p_nodes[i];
        const Variant name = node.get("name", "");
        if (as_text(name).begins_with("StateHeader")) continue;  // lane headers are UI, not bricks
        state[name] = snapshot_brick(node.get("position_offset", Vector2()), node.get("metas", Dictionary()));
    }
    state["_connections"] = snapshot_connections(p_visible, p_hidden);
    if (!p_state_metadata.is_empty()) state["_state_metadata"] = p_state_metadata.duplicate(true);
    return state;
}

Dictionary GDLinkEditorGraph::partition_by_visibility(const Array &p_edges, const Dictionary &p_node_visible) {
    Array connect;
    Array hidden;
    Dictionary processed;
    for (int64_t i = 0; i < p_edges.size(); i++) {
        const Dictionary conn = p_edges[i];
        const Variant from = conn["from_node"];
        const Variant to = conn["to_node"];
        // Ports are forced to 0 for the view (BrickFactory has one port per side); the hidden list keeps the edge as
        // is.
        const String key = connection_key(from, 0, to, 0);
        if (processed.has(key)) continue;
        processed[key] = true;
        const String from_name = as_text(from);
        const String to_name = as_text(to);
        const bool shown = p_node_visible.has(from_name) && p_node_visible.has(to_name) &&
                (bool)p_node_visible[from_name] && (bool)p_node_visible[to_name];
        if (shown) {
            Dictionary edge;
            edge["from_node"] = from;
            edge["from_port"] = 0;
            edge["to_node"] = to;
            edge["to_port"] = 0;
            connect.push_back(edge);
        } else {
            hidden.push_back(conn);
        }
    }
    Dictionary out;
    out["connect"] = connect;
    out["hidden"] = hidden;
    return out;
}

Dictionary GDLinkEditorGraph::partition_by_user_hidden(const Array &p_edges, const Dictionary &p_user_hidden) {
    Array keep;
    Array hide;
    for (int64_t i = 0; i < p_edges.size(); i++) {
        const Dictionary conn = p_edges[i];
        if (flag(p_user_hidden, conn.get("from_node", "")) || flag(p_user_hidden, conn.get("to_node", ""))) {
            hide.push_back(conn.duplicate());
        } else {
            keep.push_back(conn);
        }
    }
    Dictionary out;
    out["keep"] = keep;
    out["hide"] = hide;
    return out;
}

// ---- State lanes and Flow Sweep -------------------------------------------------------------------------------------

namespace {

// BrickFactory.get_brick_property_configs: the registry configs for a brick ({} when the type is unknown).
Dictionary property_configs(const Variant &p_category, const Variant &p_brick_type) {
    const String id = GDLinkBrickRegistry::find_id_by_name(as_text(p_brick_type), as_text(p_category));
    if (id.is_empty()) return Dictionary();
    return GDLinkBrickRegistry::get_property_configs(id);
}

// LogicBricksEditor._get_clipboard_variable_scope / BrickFactory._variable_property_matches_scope (scope of a
// property).
String property_scope(const Dictionary &p_config, const Dictionary &p_props) {
    String fixed = as_text(p_config.get("variable_scope_fixed", ""));
    if (!fixed.is_empty()) return fixed;
    const String scope_property = as_text(p_config.get("variable_scope_property", ""));
    if (!scope_property.is_empty()) return as_text(p_props.get(scope_property, "Local"));
    return "Local";
}

String normalize_variable_name(const Variant &p_raw) {
    String value = as_text(p_raw).strip_edges();
    if (value.begins_with("[Missing] ")) value = value.trim_prefix("[Missing] ").strip_edges();
    if (value.begins_with("(Select variable)") || value.begins_with("(No ")) return "";
    return value;
}

void add_reference(Dictionary &p_refs, const String &p_scope, const Variant &p_name) {
    const String clean = normalize_variable_name(p_name);
    if (clean.is_empty()) return;
    Dictionary bucket = p_refs[p_scope == "Global" ? "global" : "local"];
    bucket[clean] = true;
}

Variant decode_variable_value(const Variant &p_encoded) {
    if (p_encoded.get_type() != Variant::STRING) return p_encoded;
    const String text = p_encoded;
    bool ok = false;
    Variant decoded = ValueParse::parse(text, ok);
    if (!ok && text.strip_edges().to_lower() != "null") return text;
    return decoded;
}

struct SweepBuilder {
    const Dictionary &categories;
    const Dictionary &outgoing;
    int64_t limit;
    Array out;

    bool full() const { return out.size() >= limit; }

    void add(const String &p_brick, const String &p_source, const String &p_target, const String &p_category,
            const String &p_event, const String &p_status, int64_t p_depth) {
        if (full()) return;
        Dictionary step;
        step["source"] = "design";
        step["tick"] = -1;
        step["event_id"] = 0;
        step["category"] = p_category;
        step["event"] = p_event;
        step["brick_id"] = p_brick;
        step["source_brick_id"] = p_source;
        step["target_brick_id"] = p_target;
        step["depth"] = p_depth;
        step["status"] = p_status;
        Array entry;
        entry.push_back(step);
        out.push_back(entry);
    }

    bool has_targets(const String &p_id) const { return outgoing.has(p_id) && !Array(outgoing[p_id]).is_empty(); }

    void path(const String &p_source, Dictionary p_visited, int64_t p_depth) {
        if (p_depth > 50 || full()) return;
        p_visited[p_source] = true;
        Array targets = Array(outgoing.get(p_source, Array())).duplicate();
        targets.sort();
        for (int64_t i = 0; i < targets.size() && !full(); i++) {
            const String target = targets[i];
            if (!categories.has(target)) continue;  // not a GraphNode
            const String category = as_text(categories[target]);
            add(target, p_source, target, "connection", "preview", "possible", p_depth);
            add(target, p_source, target, category.to_lower(), "preview", "possible", p_depth);
            if (p_visited.has(target)) {
                add(target, p_source, target, category.to_lower(), "terminal", "terminal", p_depth);
                continue;
            }
            if (has_targets(target)) {
                path(target, p_visited.duplicate(), p_depth + 1);
            } else if (category != "Executor") {
                add(target, p_source, target, category.to_lower(), "terminal", "terminal", p_depth);
            }
        }
    }
};

}  // namespace

Dictionary GDLinkEditorGraph::apply_state_mask(
        const Array &p_selected, const String &p_operation, int64_t p_state_index) {
    const int64_t state_index = p_state_index < 0 ? 0 : p_state_index;
    const int64_t bit = int64_t(1) << state_index;
    Array changes;
    Array cleared;
    for (int64_t i = 0; i < p_selected.size(); i++) {
        const Dictionary node = p_selected[i];
        const int64_t current = as_int(node.get("mask", 1));
        int64_t mask = current;
        if (p_operation == "SET") {
            mask = bit;
        } else if (p_operation == "ADD") {
            mask |= bit;
        } else if (p_operation == "REMOVE") {
            mask &= ~bit;
            if (mask == 0) {  // a brick in no State would vanish: back to State 1, with a warning from the caller
                cleared.push_back(node.get("name", ""));
                mask = 1;
            }
        }
        if (mask != current) {
            Dictionary change;
            change["name"] = node.get("name", "");
            change["mask"] = mask;
            changes.push_back(change);
        }
    }
    String description;
    if (p_operation == "SET")
        description = vformat("Assign %d brick(s) to State %d", changes.size(), state_index);
    else if (p_operation == "ADD")
        description = vformat("Add %d brick(s) to State %d", changes.size(), state_index);
    else if (p_operation == "REMOVE")
        description = vformat("Remove %d brick(s) from State %d", changes.size(), state_index);
    Dictionary out;
    out["changes"] = changes;
    out["cleared"] = cleared;
    out["count"] = changes.size();
    out["description"] = description;
    return out;
}

Array GDLinkEditorGraph::flow_sweep_design_path(
        const Array &p_edges, const Dictionary &p_categories, const Array &p_selected, int64_t p_limit) {
    Dictionary outgoing;
    for (int64_t i = 0; i < p_edges.size(); i++) {
        const Dictionary conn = p_edges[i];
        const String from = as_text(conn.get("from_node", ""));
        const String to = as_text(conn.get("to_node", ""));
        if (from.is_empty() || to.is_empty()) continue;
        if (!outgoing.has(from)) outgoing[from] = Array();
        Array list = outgoing[from];
        list.push_back(to);
    }
    Array roots;
    for (int64_t i = 0; i < p_selected.size(); i++) {
        const String name = as_text(p_selected[i]);
        if (p_categories.has(name) && as_text(p_categories[name]) == "Listener") roots.push_back(name);
    }
    if (roots.is_empty()) {
        const Array names = p_categories.keys();
        for (int64_t i = 0; i < names.size(); i++) {
            if (as_text(p_categories[names[i]]) == "Listener") roots.push_back(as_text(names[i]));
        }
    }
    roots.sort();
    SweepBuilder b{ p_categories, outgoing, p_limit, Array() };
    for (int64_t i = 0; i < roots.size() && !b.full(); i++) {
        const String root = roots[i];
        b.add(root, "", "", "listener", "preview", "possible", 0);
        if (!b.has_targets(root)) {
            b.add(root, "", "", "listener", "terminal", "terminal", 0);
            continue;
        }
        b.path(root, Dictionary(), 0);
    }
    return b.out;
}

Dictionary GDLinkEditorGraph::rename_variable_references(
        const Array &p_records, const String &p_scope, const String &p_old_name, const String &p_new_name) {
    Array changed;
    if (!(p_old_name.strip_edges().is_empty() || p_new_name.strip_edges().is_empty() || p_old_name == p_new_name)) {
        for (int64_t i = 0; i < p_records.size(); i++) {
            const Dictionary record = p_records[i];
            Dictionary props = Dictionary(record.get("properties", Dictionary())).duplicate(true);
            bool hit = false;
            const Dictionary configs = property_configs(record.get("category", ""), record.get("brick_type", ""));
            const Array config_names = configs.keys();
            for (int64_t c = 0; c < config_names.size(); c++) {
                const Dictionary config = configs[config_names[c]];
                if (as_text(config.get("type", "")) != "variable_name") continue;
                if (property_scope(config, props) != p_scope) continue;
                if (as_text(props.get(config_names[c], "")) == p_old_name) {
                    props[config_names[c]] = p_new_name;
                    hit = true;
                }
            }
            const Array keys = props.keys();
            for (int64_t k = 0; k < keys.size(); k++) {
                const String key = as_text(keys[k]);
                if (!key.ends_with("_var_name")) continue;
                if (as_text(props.get(key, "")) != p_old_name) continue;
                const String base = key.trim_suffix("_var_name");
                const String inline_scope = (bool)props.get(base + String("_var_scope"), false) ? "Global" : "Local";
                if (inline_scope != p_scope) continue;
                props[key] = p_new_name;
                hit = true;
            }
            if (hit) {
                Dictionary entry;
                entry["index"] = i;
                entry["properties"] = props;
                changed.push_back(entry);
            }
        }
    }
    Dictionary out;
    out["changed"] = changed;
    out["count"] = changed.size();
    return out;
}

Dictionary GDLinkEditorGraph::collect_variable_references(const Array &p_bricks) {
    Dictionary refs;
    refs["local"] = Dictionary();
    refs["global"] = Dictionary();
    for (int64_t i = 0; i < p_bricks.size(); i++) {
        if (p_bricks[i].get_type() != Variant::DICTIONARY) continue;
        const Dictionary brick = p_bricks[i];
        const Dictionary props = brick.get("properties", Dictionary());
        const Dictionary configs =
                property_configs(brick.get("category", ""), brick.get("brick_type", brick.get("type", "")));
        const Array config_names = configs.keys();
        for (int64_t c = 0; c < config_names.size(); c++) {
            const Dictionary config = configs[config_names[c]];
            if (as_text(config.get("type", "")) != "variable_name") continue;
            if (!props.has(config_names[c])) continue;
            add_reference(refs, property_scope(config, props), props.get(config_names[c], ""));
        }
        const Array keys = props.keys();
        for (int64_t k = 0; k < keys.size(); k++) {
            const String key = as_text(keys[k]);
            if (key.ends_with("_var_mode") && (bool)props.get(keys[k], false)) {
                const String base = key.substr(0, key.length() - 9);
                const String scope = (bool)props.get(base + String("_var_scope"), false) ? "Global" : "Local";
                add_reference(refs, scope, props.get(base + String("_var_name"), ""));
            } else if (key.ends_with("_var_index_var_name")) {
                const String base = key.trim_suffix("_var_index_var_name");
                const String scope = (bool)props.get(base + String("_var_index_var_scope"), false) ? "Global" : "Local";
                add_reference(refs, scope, props.get(keys[k], ""));
            }
        }
    }
    return refs;
}

Dictionary GDLinkEditorGraph::plan_clipboard_variables(
        const Dictionary &p_payload, const Dictionary &p_existing_local, const Dictionary &p_existing_global) {
    Dictionary local_out;
    Dictionary global_out;
    if (p_payload.get("local", Dictionary()).get_type() == Variant::DICTIONARY) {
        const Dictionary local = p_payload.get("local", Dictionary());
        const Array names = local.keys();
        for (int64_t i = 0; i < names.size(); i++) {
            if (p_existing_local.has(names[i])) continue;
            const Dictionary entry = local[names[i]];
            Dictionary plan;
            plan["value"] = decode_variable_value(entry.get("value", Variant()));
            const String type = as_text(entry.get("type", ""));
            if (!type.is_empty()) plan["type"] = type;
            if (entry.has("constraints") && entry["constraints"].get_type() == Variant::DICTIONARY)
                plan["constraints"] = entry["constraints"];
            if ((bool)entry.get("debug", false)) plan["debug"] = true;
            local_out[names[i]] = plan;
        }
    }
    if (p_payload.get("global", Dictionary()).get_type() == Variant::DICTIONARY) {
        const Dictionary global = p_payload.get("global", Dictionary());
        const Array names = global.keys();
        for (int64_t i = 0; i < names.size(); i++) {
            if (p_existing_global.has(names[i])) continue;
            Dictionary restored = Dictionary(global[names[i]]).duplicate(true);
            restored["value"] = decode_variable_value(restored.get("value", Variant()));
            global_out[names[i]] = restored;
        }
    }
    Dictionary out;
    out["local"] = local_out;
    out["global"] = global_out;
    return out;
}

Dictionary GDLinkEditorGraph::plan_paste(
        const Dictionary &p_payload, const Array &p_new_ids, int64_t p_state_index, const Array &p_existing_names) {
    const int64_t mask = int64_t(1) << (p_state_index < 0 ? 0 : p_state_index);
    const Array source = p_payload.get("bricks", Array());
    Array bricks;
    Dictionary id_map;
    Dictionary present;
    for (int64_t i = 0; i < p_existing_names.size(); i++) present[as_text(p_existing_names[i])] = true;
    for (int64_t i = 0; i < source.size(); i++) {
        Dictionary brick = Dictionary(source[i]).duplicate(true);
        if (brick.has("properties")) {
            Dictionary props = brick["properties"];
            props["state_mask"] = mask;
        }
        const Variant new_id = i < p_new_ids.size() ? p_new_ids[i] : Variant(vformat("brick_%d", i));
        id_map[brick.get("name", "")] = new_id;
        present[as_text(new_id)] = true;
        bricks.push_back(brick);
    }
    Array connections;
    const Array source_edges = p_payload.get("connections", Array());
    for (int64_t i = 0; i < source_edges.size(); i++) {
        const Dictionary conn = source_edges[i];
        const Variant old_from = conn.get("from_brick", "");
        const Variant old_to = conn.get("to_brick", "");
        const Variant new_from = id_map.get(old_from, old_from);
        const Variant new_to = id_map.get(old_to, old_to);
        if (!present.has(as_text(new_from)) || !present.has(as_text(new_to))) continue;
        Dictionary edge;
        edge["from_node"] = new_from;
        edge["from_port"] = 0;  // one visible socket per side
        edge["to_node"] = new_to;
        edge["to_port"] = 0;
        connections.push_back(edge);
    }
    Dictionary state_meta;
    const Dictionary states = p_payload.get("states_data", Dictionary());
    if (!states.is_empty()) state_meta = Dictionary(states[states.keys()[0]]).duplicate(true);
    Dictionary out;
    out["bricks"] = bricks;
    out["id_map"] = id_map;
    out["connections"] = connections;
    out["state_meta"] = state_meta;
    return out;
}
