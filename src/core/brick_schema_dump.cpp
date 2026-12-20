/**
 * brick_schema.json producer.
 *
 * Envelope: {format, format_revision, identity, payload, schema_sha256}. The payload holds every registered brick
 * (sorted by id) with lossless tagged values; schema_sha256 is SHA-256 over the payload's canonical bytes. Canonical
 * JSON = sorted object keys, no whitespace, UTF-8, the same escaping as Python's
 * json.dumps(sort_keys=True, separators=(",", ":"), ensure_ascii=False), so a builder can re-hash independently.
 * Numbers that come from Variants are strings inside tags; the only bare JSON numbers are small integers.
 */

#include "brick_registry.h"
#include "build_identity.gen.h"

#include <godot_cpp/classes/hashing_context.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <cmath>
#include <cstdio>

using namespace godot;

namespace {

constexpr int FORMAT_REVISION = 1;
constexpr int REGISTRY_REVISION = 1;

String num_text(double p_value) {
    if (p_value == 0.0 && std::signbit(p_value)) { return "-0.0"; }
    char buf[40];
    (void)std::snprintf(buf, sizeof(buf), "%.17g", p_value);
    String s(buf);
    if (!s.contains(".") && !s.contains("e") && !s.contains("n") && !s.contains("i")) { s += ".0"; }
    return s;
}

// Tagged, lossless Variant encoding. Unsupported kinds (Object, Callable, RID, NaN/Inf) add an error.
Variant encode(const Variant &p_value, Array &r_errors, const String &p_where) {
    Dictionary t;
    switch (p_value.get_type()) {
        case Variant::NIL: t["kind"] = "nil"; break;
        case Variant::BOOL:
            t["kind"] = "bool";
            t["value"] = p_value;
            break;
        case Variant::INT:
            t["kind"] = "int";
            t["value"] = String::num_int64(p_value.operator int64_t());
            break;
        case Variant::FLOAT: {
            const double f = p_value;
            if (!std::isfinite(f)) { r_errors.push_back(vformat("%s: non-finite float default", p_where)); }
            t["kind"] = "float";
            t["value"] = num_text(f);
        } break;
        case Variant::STRING:
            t["kind"] = "string";
            t["value"] = p_value;
            break;
        case Variant::STRING_NAME:
            t["kind"] = "string_name";
            t["value"] = String(p_value.operator StringName());
            break;
        case Variant::NODE_PATH:
            t["kind"] = "node_path";
            t["value"] = String(p_value.operator NodePath());
            break;
        case Variant::VECTOR2: {
            const Vector2 v = p_value;
            t["kind"] = "vector2";
            Array c;
            c.push_back(num_text(v.x));
            c.push_back(num_text(v.y));
            t["components"] = c;
        } break;
        case Variant::VECTOR3: {
            const Vector3 v = p_value;
            t["kind"] = "vector3";
            Array c;
            c.push_back(num_text(v.x));
            c.push_back(num_text(v.y));
            c.push_back(num_text(v.z));
            t["components"] = c;
        } break;
        case Variant::COLOR: {
            const Color v = p_value;
            t["kind"] = "color";
            Array c;
            c.push_back(num_text(v.r));
            c.push_back(num_text(v.g));
            c.push_back(num_text(v.b));
            c.push_back(num_text(v.a));
            t["components"] = c;
        } break;
        case Variant::ARRAY: {
            const Array a = p_value;
            Array items;
            for (int i = 0; i < a.size(); i++) { items.push_back(encode(a[i], r_errors, p_where)); }
            t["kind"] = "array";
            t["items"] = items;
        } break;
        case Variant::DICTIONARY: {
            // Ordered entry pairs, so non-string keys survive; order follows the source dictionary.
            const Dictionary d = p_value;
            const Array keys = d.keys();
            Array entries;
            for (int i = 0; i < keys.size(); i++) {
                Array pair;
                pair.push_back(encode(keys[i], r_errors, p_where));
                pair.push_back(encode(d[keys[i]], r_errors, p_where));
                entries.push_back(pair);
            }
            t["kind"] = "dictionary";
            t["entries"] = entries;
        } break;
        default:
            r_errors.push_back(
                    vformat("%s: unsupported value kind %s", p_where, Variant::get_type_name(p_value.get_type())));
            t["kind"] = "unsupported";
            break;
    }
    return t;
}

void write_string(String &r_out, const String &p_text) {
    r_out += "\"";
    for (int i = 0; i < p_text.length(); i++) {
        const char32_t c = p_text[i];
        switch (c) {
            case '"': r_out += "\\\""; break;
            case '\\': r_out += "\\\\"; break;
            case '\n': r_out += "\\n"; break;
            case '\r': r_out += "\\r"; break;
            case '\t': r_out += "\\t"; break;
            case '\b': r_out += "\\b"; break;
            case '\f': r_out += "\\f"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    (void)std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                    r_out += buf;
                } else {
                    r_out += String::chr(c);
                }
        }
    }
    r_out += "\"";
}

// Canonical JSON of a tree made of Dictionary (string keys), Array, String, bool, int and nil.
void write_canonical(String &r_out, const Variant &p_value) {
    switch (p_value.get_type()) {
        case Variant::NIL: r_out += "null"; break;
        case Variant::BOOL: r_out += p_value.operator bool() ? "true" : "false"; break;
        case Variant::INT: r_out += String::num_int64(p_value.operator int64_t()); break;
        case Variant::STRING:
        case Variant::STRING_NAME: write_string(r_out, p_value.operator String()); break;
        case Variant::ARRAY: {
            const Array a = p_value;
            r_out += "[";
            for (int i = 0; i < a.size(); i++) {
                if (i > 0) r_out += ",";
                write_canonical(r_out, a[i]);
            }
            r_out += "]";
        } break;
        case Variant::DICTIONARY: {
            const Dictionary d = p_value;
            PackedStringArray keys;
            const Array raw = d.keys();
            for (int i = 0; i < raw.size(); i++) { keys.push_back(raw[i].operator String()); }
            keys.sort();  // code-point order, as Python sorts str keys
            r_out += "{";
            for (int i = 0; i < keys.size(); i++) {
                if (i > 0) r_out += ",";
                write_string(r_out, keys[i]);
                r_out += ":";
                write_canonical(r_out, d[keys[i]]);
            }
            r_out += "}";
        } break;
        default: write_string(r_out, p_value.operator String()); break;  // not produced by this file
    }
}

const char *category_text(LogicBrick::BrickType p) {
    switch (p) {
        case LogicBrick::TYPE_LISTENER: return "Listener";
        case LogicBrick::TYPE_GATE: return "Gate";
        default: return "Executor";
    }
}

Dictionary brick_entry(const GDLinkBrickSchema &s, const PackedStringArray &p_internal_ids, Array &r_errors) {
    Dictionary b;
    b["id"] = s.id;
    b["category"] = category_text(s.category);
    b["display_name"] = s.name;
    b["native_class"] = s.native_class;
    b["availability"] = p_internal_ids.has(s.id) ? "internal" : "public";
    b["status"] = s.unavailable ? "unavailable" : (s.experimental ? "experimental" : "stable");
    Dictionary menu;
    menu["group"] = s.menu;
    menu["slot"] = s.menu_slot;
    menu["separator_before"] = s.menu_separator;
    menu["icon"] = s.icon;
    menu["dimension_icons"] = encode(s.menu_icons, r_errors, s.id + String(".menu_icons"));
    menu["tooltip"] = s.menu_tooltip;
    menu["host_labelled"] = s.host_labelled;
    b["menu"] = menu;
    Dictionary hosts;
    hosts["dimension"] = s.dimension;
    Array allowed = GDLinkBrickRegistry::hosts_of(s);
    hosts["allowed"] = allowed;
    hosts["camera_counts_as_its_dimension"] = true;
    hosts["hidden_on_node2d"] = s.hidden_on_node2d;
    hosts["target_ui_exception"] = s.remote_target;
    b["hosts"] = hosts;
    Array prefixes;
    for (int i = 0; i < s.open_prefixes.size(); i++) { prefixes.push_back(s.open_prefixes[i]); }
    b["open_prefixes"] = prefixes;
    Array props;
    for (const GDLinkPropSpec &p : s.props) {
        const String where = s.id + String(".") + p.key;
        Dictionary e;
        e["key"] = p.key;
        e["widget"] = p.type;
        e["value_kind"] = String(Variant::get_type_name(p.default_value.get_type())).to_lower();
        e["default"] = encode(p.default_value, r_errors, where);
        e["label"] = p.label;
        e["tooltip"] = p.tooltip;
        if (p.type == "option") {
            if (!p.options.is_empty()) {
                const Dictionary encoded = encode(p.options, r_errors, where);
                e["options"] = encoded["items"];
            } else if (p.extras.get("state_options", false).operator bool()) {
                e["options_provider"] = "states";  // filled at edit time with the scene's state names
            } else if (p.extras.get("action_options", false).operator bool()) {
                e["options_provider"] = "input_actions";  // filled at edit time with the project's InputMap actions
            } else {
                r_errors.push_back(vformat("%s: option without options or a named provider", where));
            }
        }
        if (p.min.get_type() != Variant::NIL) e["min"] = encode(p.min, r_errors, where);
        if (p.max.get_type() != Variant::NIL) e["max"] = encode(p.max, r_errors, where);
        if (p.step.get_type() != Variant::NIL) e["step"] = encode(p.step, r_errors, where);
        if (!p.visible_if.is_empty()) e["visible_if"] = encode(p.visible_if, r_errors, where);
        if (p.hidden) e["hidden"] = true;
        if (!p.pack_group.is_empty()) e["pack_group"] = p.pack_group;
        if (!p.variable_scope_property.is_empty()) e["variable_scope_property"] = p.variable_scope_property;
        if (!p.extras.is_empty()) e["hints"] = encode(p.extras, r_errors, where);
        props.push_back(e);
    }
    b["properties"] = props;
    return b;
}

String sha256_hex(const String &p_text) {
    Ref<HashingContext> ctx;
    ctx.instantiate();
    ctx->start(HashingContext::HASH_SHA256);
    ctx->update(p_text.to_utf8_buffer());
    return ctx->finish().hex_encode();
}

} // namespace

Dictionary GDLinkBrickRegistry::export_schema_json() {
    Array errors;
    const PackedStringArray registry_errors = get_registry_errors();
    for (int i = 0; i < registry_errors.size(); i++) { errors.push_back("registry: " + registry_errors[i]); }
    PackedStringArray internal_ids = String(GDLINK_INTERNAL_IDS).split(",", false);

    Array bricks;
    const PackedStringArray ids = get_brick_ids();  // sorted by id
    for (int i = 0; i < ids.size(); i++) { bricks.push_back(brick_entry(*find(ids[i]), internal_ids, errors)); }
    Dictionary bindings;
    Array suffixes;
    for (const char *suffix : { "_var_mode", "_var_name", "_var_scope", "_var_debug", "_var_index",
                 "_var_index_var_mode", "_var_index_var_name", "_var_index_var_scope" }) {
        suffixes.push_back(suffix);
    }
    bindings["property_suffixes"] = suffixes;
    Array components;
    components.push_back("_x");
    components.push_back("_y");
    components.push_back("_z");
    bindings["component_suffixes"] = components;
    bindings["reserved_keys"] = Array::make("state_mask", "verbose");
    Dictionary payload;
    payload["bricks"] = bricks;
    payload["variable_bindings"] = bindings;

    String payload_json;
    write_canonical(payload_json, payload);

    Dictionary identity;
    identity["addon_version"] = GDLINK_ADDON_VERSION;
    identity["source_revision"] = GDLINK_SOURCE_REVISION;
    identity["source_verified"] = (bool)GDLINK_SOURCE_VERIFIED;
    identity["variant"] = GDLINK_VARIANT;
    identity["manifest_revision"] = GDLINK_MANIFEST_SHA256;
    identity["registry_revision"] = REGISTRY_REVISION;
    Dictionary graphs;
    Array accepts = Array::make("2");
    if (String(GDLINK_VARIANT) == "internal") {
        accepts.push_back("1.0");  // internal migration aid only (converted on load, never written)
    }
    graphs["accepts"] = accepts;
    graphs["emits"] = Array::make("2");
    identity["graph_versions"] = graphs;

    const String digest = sha256_hex(payload_json);
    // Keys in sorted order: format, format_revision, identity, payload, schema_sha256.
    String json = "{";
    json += "\"format\":\"gdlink.brick_schema\",";
    json += "\"format_revision\":" + itos(FORMAT_REVISION) + ",";
    json += "\"identity\":";
    write_canonical(json, identity);
    json += ",\"payload\":" + payload_json;
    json += ",\"schema_sha256\":\"" + digest + "\"}";

    Dictionary out;
    out["ok"] = errors.is_empty();
    out["json"] = json;
    out["schema_sha256"] = digest;
    out["errors"] = errors;
    return out;
}
