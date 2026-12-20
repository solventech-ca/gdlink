#include "graph.h"

#include "brick_registry.h"
#include "editor_metadata.h"
#include "build_identity.gen.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/memory.hpp>

#include <cmath>
#include <set>
#include <string>

using namespace godot;

namespace {

constexpr int64_t DEFAULT_MAX_BRICKS = 10000;
constexpr int64_t DEFAULT_MAX_CONNECTIONS = 100000;
constexpr int64_t DEFAULT_MAX_DIAGNOSTICS = 64;
constexpr int64_t STATE_MASK_MAX = (int64_t(1) << 30) - 1;
constexpr double MAX_EXACT_INT = 9007199254740992.0;  // 2^53

struct Diagnostics {
    Array items;
    int64_t limit = DEFAULT_MAX_DIAGNOSTICS;
    bool truncated = false;
    int64_t count = 0;

    void add(const String &p_kind, const String &p_message, const String &p_brick = String(),
            const String &p_key = String()) {
        count++;
        if (items.size() >= limit) {
            truncated = true;
            return;
        }
        Dictionary d;
        d["kind"] = p_kind;
        d["message"] = p_message;
        if (!p_brick.is_empty()) d["brick"] = p_brick;
        if (!p_key.is_empty()) d["key"] = p_key;
        items.push_back(d);
    }
    Array finish() {
        if (truncated) {
            Dictionary d;
            d["kind"] = "diagnostics_truncated";
            d["message"] = vformat("%d further problem(s) not listed", count - items.size());
            items.push_back(d);
        }
        return items;
    }
};

const char *category_text(LogicBrick::BrickType p) {
    switch (p) {
        case LogicBrick::TYPE_LISTENER: return "Listener";
        case LogicBrick::TYPE_GATE: return "Gate";
        default: return "Executor";
    }
}

int64_t dict_int(const Dictionary &d, const char *key, int64_t fallback) {
    const Variant v = d.get(key, Variant());
    if (v.get_type() == Variant::INT) return v;
    if (v.get_type() == Variant::FLOAT) return (int64_t)v.operator double();
    return fallback;
}

bool is_integral(const Variant &v, int64_t &r_out) {
    if (v.get_type() == Variant::INT) {
        r_out = v;
        return true;
    }
    if (v.get_type() == Variant::FLOAT) {
        const double f = v;
        if (std::isfinite(f) && f == std::floor(f) && std::fabs(f) <= MAX_EXACT_INT) {
            r_out = (int64_t)f;
            return true;
        }
    }
    return false;
}

// Binding sidecar "<prop>[_x|_y|_z]_var_<field>": the expected type of its value, or NIL when the key is not one.
Variant::Type binding_type(const GDLinkBrickSchema &s, const String &p_key) {
    static const char *SUFFIXES[] = { "_var_index_var_mode", "_var_index_var_name", "_var_index_var_scope",
        "_var_index", "_var_mode", "_var_name", "_var_scope", "_var_debug" };
    for (const char *suffix : SUFFIXES) {
        if (!p_key.ends_with(suffix)) { continue; }
        String base = p_key.substr(0, p_key.length() - String(suffix).length());
        bool known = s.find_prop(base) != nullptr;
        if (!known && (base.ends_with("_x") || base.ends_with("_y") || base.ends_with("_z"))) {
            known = s.find_prop(base.substr(0, base.length() - 2)) != nullptr;
        }
        if (!known) { return Variant::NIL; }
        const String sfx(suffix);
        if (sfx.ends_with("_name")) return Variant::STRING;
        if (sfx == "_var_index") return Variant::INT;
        return Variant::BOOL;
    }
    return Variant::NIL;
}

// One property value against its spec. Returns the value to keep (the default when unusable) and records diagnostics.
Variant check_prop(const GDLinkPropSpec &p, const Variant &v, Diagnostics &diag, const String &brick) {
    const Variant::Type t = v.get_type();
    const Variant::Type want = p.default_value.get_type();
    if (t == Variant::FLOAT && !std::isfinite(v.operator double())) {
        diag.add("nonfinite_value", vformat("%s.%s is not a finite number; default used", brick, p.key), brick, p.key);
        return p.default_value.duplicate(true);
    }
    Variant out = v;
    if (p.type == "option" && !p.options.is_empty()) {
        Variant probe = (t == Variant::STRING_NAME) ? Variant(v.operator String()) : v;
        const Dictionary aliases = p.extras.get("option_aliases", Dictionary());
        if (!p.options.has(probe) && aliases.has(probe)) {
            diag.add("option_alias", vformat("%s.%s: old spelling %s -> %s", brick, p.key, probe, aliases[probe]),
                    brick, p.key);
            probe = aliases[probe];  // a documented old spelling of an option
        }
        if (!p.options.has(probe)) {
            diag.add("invalid_option", vformat("%s.%s: %s is not one of its options; default used", brick, p.key, v),
                    brick, p.key);
            return p.default_value.duplicate(true);
        }
        return probe;
    }
    if (want == Variant::INT) {
        int64_t i;
        if (t == Variant::FLOAT && std::isfinite(v.operator double()) &&
                std::fabs(v.operator double()) <= MAX_EXACT_INT && !is_integral(v, i)) {
            // The native brick reads it as int64 (truncation); keep that value and report it.
            i = (int64_t)v.operator double();
            diag.add("property_type",
                    vformat("%s.%s: %s is not a whole number; %d used, as the brick reads it", brick, p.key, v, i),
                    brick, p.key);
            return i;
        }
        if (t == Variant::BOOL || !is_integral(v, i)) {
            diag.add("property_type", vformat("%s.%s: %s is not a whole number; default used", brick, p.key, v), brick,
                    p.key);
            return p.default_value.duplicate(true);
        }
        out = i;
    } else if (want == Variant::FLOAT) {
        if (t != Variant::INT && t != Variant::FLOAT) {
            diag.add(
                    "property_type", vformat("%s.%s: %s is not a number; default used", brick, p.key, v), brick, p.key);
            return p.default_value.duplicate(true);
        }
        out = v.operator double();
    } else if (want == Variant::STRING || want == Variant::STRING_NAME || want == Variant::NODE_PATH) {
        if (want == Variant::STRING && (t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL)) {
            // Several text fields are polymorphic in the native code (e.g. Variable "value" with type Auto): keep the
            // saved scalar, as the brick reads it, and report it.
            diag.add("property_type",
                    vformat("%s.%s: %s is not text (kept, the brick reads it as given)", brick, p.key, v), brick,
                    p.key);
            return v;
        }
        if (t != Variant::STRING && t != Variant::STRING_NAME && t != Variant::NODE_PATH) {
            diag.add("property_type", vformat("%s.%s: %s is not text; default used", brick, p.key, v), brick, p.key);
            return p.default_value.duplicate(true);
        }
        const String text = v.operator String();
        out = want == Variant::NODE_PATH ? Variant(NodePath(text))
                                         : (want == Variant::STRING_NAME ? Variant(StringName(text)) : Variant(text));
    } else if (want != Variant::NIL && t != want) {
        diag.add("property_type",
                vformat("%s.%s: expected %s, got %s; default used", brick, p.key, Variant::get_type_name(want),
                        Variant::get_type_name(t)),
                brick, p.key);
        return p.default_value.duplicate(true);
    }
    if (out.get_type() == Variant::INT || out.get_type() == Variant::FLOAT) {
        const double x = out;
        double clamped = x;
        if (p.min.get_type() != Variant::NIL && x < p.min.operator double()) clamped = p.min;
        if (p.max.get_type() != Variant::NIL && x > p.max.operator double()) clamped = p.max;
        if (clamped != x) {
            // Kept as saved (the editor range is a UI limit; the native brick handles the value). Reported.
            diag.add("property_range", vformat("%s.%s: %s is outside the editor range (kept)", brick, p.key, out),
                    brick, p.key);
        }
    }
    return out;
}

bool edge_allowed(LogicBrick::BrickType from, LogicBrick::BrickType to) {
    Ref<GDLinkEditorMetadata> meta;
    meta.instantiate();
    return meta->is_category_edge_allowed(category_text(from), category_text(to));
}

bool host_ok(const GDLinkBrickSchema &s, const Dictionary &props, const String &host) {
    if (host.is_empty() || host == "Unknown") { return true; }
    const Array hosts = GDLinkBrickRegistry::hosts_of(s);
    if (hosts.has(host)) return true;
    if (host == "Camera2D" && hosts.has("Node2D")) return true;
    if (host == "Camera3D" && hosts.has("Node3D")) return true;
    // Control-only bricks may drive a Control elsewhere when target_ui names it.
    return s.remote_target && !String(props.get("target_ui", "")).strip_edges().is_empty();
}

}  // namespace

Dictionary GDLinkGraph::load(const Variant &p_graph, const Dictionary &p_options) {
    Diagnostics diag;
    const Dictionary limits = p_options.get("limits", Dictionary());
    diag.limit = dict_int(limits, "diagnostics", DEFAULT_MAX_DIAGNOSTICS);
    const String host = p_options.get("host", String());
    const bool external_only = String(p_options.get("variant", String())) == "external";
    const PackedStringArray internal_ids = String(GDLINK_INTERNAL_IDS).split(",", false);
    Dictionary out;
    auto reject = [&](const String &kind, const String &message) {
        diag.add(kind, message);
        out["status"] = "reject";
        out["graph"] = Dictionary();
        out["diagnostics"] = diag.finish();
        out["truncated"] = diag.truncated;
        return out;
    };

    if (p_graph.get_type() != Variant::DICTIONARY) { return reject("graph_shape", "a graph must be a dictionary"); }
    const Dictionary root = p_graph;
    int64_t version = -1;
    if (root.get("format", Variant()) != Variant(FORMAT) || !is_integral(root.get("version", Variant()), version) ||
            version != VERSION) {
        return reject("unsupported_version",
                vformat("not a %s version %d graph (format %s, version %s)", FORMAT, VERSION,
                        root.get("format", "<none>"), root.get("version", "<none>")));
    }
    if (root.get("bricks", Variant()).get_type() != Variant::ARRAY) {
        return reject("graph_shape", "\"bricks\" must be an array");
    }
    const Variant conns_v = root.get("connections", Array());
    if (conns_v.get_type() != Variant::ARRAY) { return reject("graph_shape", "\"connections\" must be an array"); }
    const Array bricks_in = root["bricks"];
    const Array conns_in = conns_v;
    if (bricks_in.size() > dict_int(limits, "bricks", DEFAULT_MAX_BRICKS)) {
        return reject("graph_limit", vformat("%d bricks exceed the limit", bricks_in.size()));
    }
    if (conns_in.size() > dict_int(limits, "connections", DEFAULT_MAX_CONNECTIONS)) {
        return reject("graph_limit", vformat("%d connections exceed the limit", conns_in.size()));
    }

    Array bricks_out;
    Dictionary kind_of;  // id -> BrickType (as int)
    std::set<std::string> seen;
    for (int i = 0; i < bricks_in.size(); i++) {
        if (bricks_in[i].get_type() != Variant::DICTIONARY) {
            diag.add("graph_shape", vformat("brick %d is not a dictionary; skipped", i));
            continue;
        }
        const Dictionary b = bricks_in[i];
        const String id = b.get("id", String());
        if (id.is_empty()) {
            diag.add("graph_shape", vformat("brick %d has no id; skipped", i));
            continue;
        }
        if (!seen.insert(id.utf8().get_data()).second) {
            diag.add("duplicate_brick_id", vformat("brick id '%s' is used twice; the later one is skipped", id), id);
            continue;
        }
        const String type = b.get("type", String());
        const GDLinkBrickSchema *s = GDLinkBrickRegistry::find(type);
        // Loading "as external": internal-only bricks do not exist there, even in an internal build.
        if (s && external_only && internal_ids.has(s->id)) { s = nullptr; }
        if (!s) {
            diag.add("unknown_brick", vformat("'%s' is not a brick in this build; skipped with its connections", type),
                    id);
            continue;
        }
        Dictionary props_in;
        if (b.has("props")) {
            if (b["props"].get_type() == Variant::DICTIONARY) {
                props_in = b["props"];
            } else {
                diag.add("property_type", vformat("%s: props must be a dictionary; defaults used", id), id);
            }
        }
        if (!host_ok(*s, props_in, host)) {
            diag.add("incompatible_host",
                    vformat("%s (%s) cannot run on a %s host; skipped with its connections", id, s->name, host), id);
            continue;
        }
        Dictionary props;
        for (const GDLinkPropSpec &p : s->props) { props[p.key] = p.default_value.duplicate(true); }
        const Array keys = props_in.keys();
        for (int k = 0; k < keys.size(); k++) {
            const String key = keys[k];
            const Variant &value = props_in[keys[k]];
            if (const GDLinkPropSpec *p = s->find_prop(key)) {
                props[key] = check_prop(*p, value, diag, id);
                continue;
            }
            if (key == "verbose") {
                if (value.get_type() == Variant::BOOL) {
                    props[key] = value;
                } else {
                    diag.add("property_type", vformat("%s: verbose must be true or false; dropped", id), id, key);
                }
                continue;
            }
            bool open = false;
            for (int o = 0; o < s->open_prefixes.size(); o++) {
                if (key.begins_with(s->open_prefixes[o])) { open = true; }
            }
            if (open) {
                const Variant::Type vt = value.get_type();
                if (vt == Variant::OBJECT || vt == Variant::CALLABLE || vt == Variant::SIGNAL || vt == Variant::RID ||
                        (vt == Variant::FLOAT && !std::isfinite(value.operator double()))) {
                    diag.add(
                            "property_type", vformat("%s: '%s' holds an unsupported value; dropped", id, key), id, key);
                } else {
                    props[key] = value;  // optional data, kept as given and never default-filled
                }
                continue;
            }
            const Variant::Type bt = binding_type(*s, key);
            if (bt == Variant::NIL) {
                diag.add("unknown_property", vformat("%s: '%s' is not a property of %s; dropped", id, key, s->id), id,
                        key);
                continue;
            }
            int64_t idx;
            const bool fits = bt == Variant::INT
                    ? is_integral(value, idx)
                    : (bt == Variant::STRING ? (value.get_type() == Variant::STRING ||
                                                       value.get_type() == Variant::STRING_NAME)
                                             : value.get_type() == bt);
            if (!fits) {
                diag.add("binding_type", vformat("%s: variable binding '%s' has the wrong type; dropped", id, key), id,
                        key);
                continue;
            }
            props[key] = bt == Variant::INT ? Variant(idx)
                                            : (bt == Variant::STRING ? Variant(value.operator String()) : value);
        }
        int64_t mask = 1;
        if (b.has("state_mask")) {
            int64_t m;
            if (is_integral(b["state_mask"], m) && m >= 1 && m <= STATE_MASK_MAX) {
                mask = m;
            } else {
                diag.add("state_mask",
                        vformat("%s: state_mask %s is not a valid 30-state mask; state 0 used", id, b["state_mask"]),
                        id);
            }
        }
        bool enabled = true;
        if (b.has("enabled")) {
            if (b["enabled"].get_type() == Variant::BOOL) {
                enabled = b["enabled"];
            } else {
                diag.add("property_type", vformat("%s: enabled must be true or false; true used", id), id);
            }
        }
        Dictionary brick;
        brick["id"] = id;
        brick["type"] = s->id;
        brick["enabled"] = enabled;
        brick["state_mask"] = mask;
        brick["props"] = props;
        if (b.get("editor", Variant()).get_type() == Variant::DICTIONARY) {
            brick["editor"] = Dictionary(b["editor"]).duplicate(true);
        }
        bricks_out.push_back(brick);
        kind_of[id] = (int64_t)s->category;
    }

    Array conns_out;
    for (int i = 0; i < conns_in.size(); i++) {
        if (conns_in[i].get_type() != Variant::DICTIONARY) {
            diag.add("graph_shape", vformat("connection %d is not a dictionary; dropped", i));
            continue;
        }
        const Dictionary c = conns_in[i];
        const String from = c.get("from", String());
        const String to = c.get("to", String());
        if (!kind_of.has(from) || !kind_of.has(to)) {
            diag.add("dangling_edge",
                    vformat("connection %s -> %s names a brick that is not loaded; dropped", from, to));
            continue;
        }
        int64_t port = 0;
        if (c.has("to_port") && (!is_integral(c["to_port"], port))) { port = -1; }
        const LogicBrick::BrickType from_kind = (LogicBrick::BrickType)(int64_t)kind_of[from];
        const LogicBrick::BrickType to_kind = (LogicBrick::BrickType)(int64_t)kind_of[to];
        if (port < 0 || port > 1 || (port == 1 && to_kind != LogicBrick::TYPE_GATE)) {
            diag.add("invalid_port",
                    vformat("connection %s -> %s uses input port %s, which %s does not have; dropped", from, to,
                            c.get("to_port", Variant()), to));
            continue;
        }
        if (!edge_allowed(from_kind, to_kind)) {
            diag.add("invalid_edge",
                    vformat("a %s cannot feed a %s (%s -> %s); dropped", category_text(from_kind),
                            category_text(to_kind), from, to));
            continue;
        }
        Dictionary e;
        e["from"] = from;
        e["to"] = to;
        e["to_port"] = port;
        conns_out.push_back(e);
    }

    Dictionary graph;
    graph["format"] = FORMAT;
    graph["version"] = VERSION;
    graph["bricks"] = bricks_out;
    graph["connections"] = conns_out;
    graph["states"] = root.get("states", Dictionary()).get_type() == Variant::DICTIONARY
            ? Dictionary(root.get("states", Dictionary())).duplicate(true)
            : Dictionary();
    out["status"] = diag.count == 0 ? "valid" : "partial";
    out["graph"] = graph;
    out["diagnostics"] = diag.finish();
    out["truncated"] = diag.truncated;
    return out;
}

Dictionary GDLinkGraph::to_records(const Dictionary &p_loaded_graph) {
    Array bricks;
    const Array in = p_loaded_graph.get("bricks", Array());
    for (int i = 0; i < in.size(); i++) {
        const Dictionary b = in[i];
        const GDLinkBrickSchema *s = GDLinkBrickRegistry::find(b.get("type", String()));
        if (!s) {
            continue;  // load() already reported it
        }
        Dictionary props = Dictionary(b.get("props", Dictionary())).duplicate(true);
        props["state_mask"] = b.get("state_mask", 1);
        Dictionary r;
        r["name"] = StringName(String(b.get("id", String())));
        r["brick_type"] = s->name;
        r["category"] = category_text(s->category);
        r["enabled"] = b.get("enabled", true);
        r["properties"] = props;
        const Dictionary editor = b.get("editor", Dictionary());
        r["brick_name"] = editor.get("title", String());
        r["brick_color"] = editor.get("color", Variant());
        if (editor.has("color")) r["color"] = editor["color"];  // older readers use "color"
        r["expanded"] = editor.get("expanded", true);
        r["user_hidden"] = editor.get("hidden", false);
        if (editor.has("position")) r["position"] = editor["position"];
        if (editor.has("size")) r["size"] = editor["size"];
        if (editor.get("global", Variant()).get_type() == Variant::DICTIONARY)
            r["global"] = Dictionary(editor["global"]).duplicate(true);  // Global brick group (editor only)
        bricks.push_back(r);
    }
    Array conns;
    const Array cin = p_loaded_graph.get("connections", Array());
    for (int i = 0; i < cin.size(); i++) {
        const Dictionary c = cin[i];
        Dictionary e;
        e["from_brick"] = StringName(String(c.get("from", String())));  // the keys the editor and runtime use
        e["to_brick"] = StringName(String(c.get("to", String())));
        e["from_port"] = 0;
        e["to_port"] = c.get("to_port", 0);
        conns.push_back(e);
    }
    Dictionary out;
    out["bricks"] = bricks;
    out["connections"] = conns;
    out["states"] = Dictionary(p_loaded_graph.get("states", Dictionary())).duplicate(true);
    return out;
}

Dictionary GDLinkGraph::from_records(const Array &p_bricks, const Array &p_connections, const Dictionary &p_states) {
    Diagnostics diag;
    Array bricks;
    for (int i = 0; i < p_bricks.size(); i++) {
        if (p_bricks[i].get_type() != Variant::DICTIONARY) { continue; }
        const Dictionary r = p_bricks[i];
        const String id = String(r.get("name", r.get("id", String())));
        const String id_name = r.get("brick_type", String());
        const GDLinkBrickSchema *s =
                GDLinkBrickRegistry::find(GDLinkBrickRegistry::find_id_by_name(id_name, r.get("category", String())));
        if (!s) {
            diag.add("unknown_brick",
                    vformat("%s: '%s' (%s) is not a brick in this build; not saved", id, id_name,
                            r.get("category", "")),
                    id);
            continue;
        }
        const Dictionary props_in = r.get("properties", Dictionary());
        Dictionary props;
        const Array keys = props_in.keys();
        for (int k = 0; k < keys.size(); k++) {
            const String key = keys[k];
            if (key == "state_mask") { continue; }
            const Variant &value = props_in[keys[k]];
            const GDLinkPropSpec *p = s->find_prop(key);
            if (p && value == p->default_value && value.get_type() == p->default_value.get_type()) {
                continue;  // defaults are not stored
            }
            props[key] = value;
        }
        Dictionary b;
        b["id"] = id;
        b["type"] = s->id;
        b["enabled"] = r.get("enabled", true);
        b["state_mask"] = props_in.get("state_mask", r.get("state_mask", 1));
        b["props"] = props;
        Dictionary editor;
        if (!String(r.get("brick_name", "")).is_empty()) editor["title"] = r["brick_name"];
        if (r.has("position")) editor["position"] = r["position"];
        if (r.has("size")) editor["size"] = r["size"];
        if (r.has("expanded") && !(bool)r["expanded"]) editor["expanded"] = false;  // default true is not stored
        if (r.has("user_hidden") && (bool)r["user_hidden"]) editor["hidden"] = true;  // default false is not stored
        const Variant color = r.get("brick_color", r.get("color", Variant()));
        if (color.get_type() != Variant::NIL) editor["color"] = color;
        if (r.get("global", Variant()).get_type() == Variant::DICTIONARY && !Dictionary(r["global"]).is_empty()) {
            editor["global"] =
                    Dictionary(r["global"]).duplicate(true);  // Global brick group; the runtime never reads it
        }
        if (!editor.is_empty()) b["editor"] = editor;
        bricks.push_back(b);
    }
    Array conns;
    for (int i = 0; i < p_connections.size(); i++) {
        if (p_connections[i].get_type() != Variant::DICTIONARY) { continue; }
        const Dictionary c = p_connections[i];
        Dictionary e;
        e["from"] = String(c.get("from", c.get("from_brick", String())));
        e["to"] = String(c.get("to", c.get("to_brick", String())));
        e["to_port"] = c.get("to_port", 0);
        conns.push_back(e);
    }
    Dictionary graph;
    graph["format"] = FORMAT;
    graph["version"] = VERSION;
    graph["bricks"] = bricks;
    graph["connections"] = conns;
    graph["states"] = p_states.duplicate(true);
    Dictionary out;
    out["graph"] = graph;
    out["diagnostics"] = diag.finish();
    return out;
}

Dictionary GDLinkGraph::compact(const Dictionary &p_loaded_graph) {
    Dictionary out = p_loaded_graph.duplicate(true);
    Array bricks = out.get("bricks", Array());
    for (int i = 0; i < bricks.size(); i++) {
        Dictionary b = bricks[i];
        const GDLinkBrickSchema *s = GDLinkBrickRegistry::find(b.get("type", String()));
        Dictionary props = b.get("props", Dictionary());
        if (s) {
            for (const GDLinkPropSpec &p : s->props) {
                if (props.has(p.key) && props[p.key] == p.default_value &&
                        props[p.key].get_type() == p.default_value.get_type()) {
                    props.erase(p.key);
                }
            }
        }
        if (props.get("verbose", true).get_type() == Variant::BOOL && !(bool)props.get("verbose", true)) {
            props.erase("verbose");
        }
        b["props"] = props;
        if (b.has("editor")) {
            Dictionary editor = b["editor"];
            if (editor.get("expanded", false).get_type() == Variant::BOOL && (bool)editor.get("expanded", false))
                editor.erase("expanded");
            if (editor.get("hidden", true).get_type() == Variant::BOOL && !(bool)editor.get("hidden", true))
                editor.erase("hidden");
            if (editor.is_empty())
                b.erase("editor");
            else
                b["editor"] = editor;
        }
    }
    return out;
}

Dictionary GDLinkGraph::join_global(const Dictionary &p_records) {
    const Array bricks = p_records.get("bricks", Array());
    // group|member -> index of the kept copy (lowest State), and the States of all its copies.
    Dictionary kept_index;
    Dictionary joined_mask;
    auto member_key = [](const Dictionary &r) -> String {
        const Variant g = r.get("global", Variant());
        if (g.get_type() != Variant::DICTIONARY) return String();
        const Dictionary gd = g;
        const String group = String(gd.get("group", ""));
        if (group.is_empty()) return String();
        return vformat("%s|%s", group, String(gd.get("member", r.get("name", ""))));
    };
    auto mask_of = [](const Dictionary &r) -> int64_t {
        return int64_t(Dictionary(r.get("properties", Dictionary())).get("state_mask", 1));
    };
    auto lowest = [](int64_t m) -> int64_t { return m & -m; };
    for (int64_t i = 0; i < bricks.size(); i++) {
        const Dictionary r = bricks[i];
        const String key = member_key(r);
        if (key.is_empty()) continue;
        const int64_t m = mask_of(r);
        if (!kept_index.has(key)) {
            kept_index[key] = i;
            joined_mask[key] = m;
            continue;
        }
        joined_mask[key] = int64_t(joined_mask[key]) | m;
        const int64_t kept_mask = mask_of(bricks[int64_t(kept_index[key])]);
        if (m != 0 && (kept_mask == 0 || (uint64_t)lowest(m) < (uint64_t)lowest(kept_mask))) kept_index[key] = i;
    }
    if (kept_index.is_empty()) return p_records;

    Dictionary alias;  // joined copy name -> kept name
    for (int64_t i = 0; i < bricks.size(); i++) {
        const Dictionary r = bricks[i];
        const String key = member_key(r);
        if (key.is_empty()) continue;
        const int64_t k = kept_index[key];
        if (k != i) alias[String(r.get("name", ""))] = String(Dictionary(bricks[k]).get("name", ""));
    }
    Array out_bricks;
    for (int64_t i = 0; i < bricks.size(); i++) {
        const Dictionary r = bricks[i];
        const String key = member_key(r);
        if (!key.is_empty() && int64_t(kept_index[key]) != i) continue;
        Dictionary c = r.duplicate(true);
        Dictionary props = c.get("properties", Dictionary());
        if (!key.is_empty()) props["state_mask"] = joined_mask[key];
        // Only properties that name a brick follow a joined copy; free text equal to a copy's name stays as it is.
        static const char *const brick_refs[] = { "executor_id" };
        for (const char *ref : brick_refs) {
            const Variant v = props.get(ref, Variant());
            if ((v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME) && alias.has(String(v))) {
                props[ref] = alias[String(v)];
            }
        }
        c["properties"] = props;
        out_bricks.push_back(c);
    }
    Array out_conns;
    std::set<std::string> seen;
    const Array conns = p_records.get("connections", Array());
    for (int64_t i = 0; i < conns.size(); i++) {
        Dictionary e = Dictionary(conns[i]).duplicate(true);
        const String from = String(e.get("from_brick", ""));
        const String to = String(e.get("to_brick", ""));
        if (alias.has(from)) e["from_brick"] = StringName(String(alias[from]));
        if (alias.has(to)) e["to_brick"] = StringName(String(alias[to]));
        const String k = vformat("%s:%d->%s:%d", String(e.get("from_brick", "")), int64_t(e.get("from_port", 0)),
                String(e.get("to_brick", "")), int64_t(e.get("to_port", 0)));
        if (!seen.insert(std::string(k.utf8().get_data())).second) continue;
        out_conns.push_back(e);
    }
    Dictionary out = p_records.duplicate(false);
    out["bricks"] = out_bricks;
    out["connections"] = out_conns;
    return out;
}

void GDLinkGraph::_bind_methods() {
    ClassDB::bind_static_method("GDLinkGraph", D_METHOD("join_global", "records"), &GDLinkGraph::join_global);
    ClassDB::bind_static_method(
            "GDLinkGraph", D_METHOD("load", "graph", "options"), &GDLinkGraph::load, DEFVAL(Dictionary()));
    ClassDB::bind_static_method("GDLinkGraph", D_METHOD("to_records", "loaded_graph"), &GDLinkGraph::to_records);
    ClassDB::bind_static_method(
            "GDLinkGraph", D_METHOD("from_records", "bricks", "connections", "states"), &GDLinkGraph::from_records);
    ClassDB::bind_static_method("GDLinkGraph", D_METHOD("compact", "loaded_graph"), &GDLinkGraph::compact);
}
